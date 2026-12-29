#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "esp_console.h"
#include "esp_event.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#define TAG "iperf3-client"

#define IPERF3_STATE_TEST_STARTED 4
#define IPERF3_STATE_EXCHANGE_RESULTS 5
#define IPERF3_STATE_DONE 8
#define IPERF3_STATE_ERROR 7
#define IPERF3_STATE_EXCHANGE_TEST_RESULTS 3

#define MAX_STREAMS 8
#define MAX_LEN 262144
#define MIN_LEN 1024
#define RESULTS_CAP 16384
#define RECV_SCRATCH 4096

static bool wifi_connected;
static EventGroupHandle_t wifi_events;
static int wifi_retry;

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (wifi_retry < CONFIG_IPERF3_WIFI_MAX_RETRY) {
            esp_wifi_connect();
            wifi_retry++;
        } else {
            xEventGroupSetBits(wifi_events, BIT1);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        wifi_retry = 0;
        wifi_connected = true;
        xEventGroupSetBits(wifi_events, BIT0);
    }
}

static void wifi_init(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    wifi_events = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        wifi_event_handler, NULL, NULL));
    wifi_config_t wifi_cfg = {0};
    strlcpy((char *)wifi_cfg.sta.ssid, CONFIG_IPERF3_WIFI_SSID,
            sizeof(wifi_cfg.sta.ssid));
    strlcpy((char *)wifi_cfg.sta.password, CONFIG_IPERF3_WIFI_PASSWORD,
            sizeof(wifi_cfg.sta.password));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    EventBits_t bits = xEventGroupWaitBits(wifi_events, BIT0 | BIT1, pdTRUE,
                                           pdFALSE, pdMS_TO_TICKS(20000));
    if (bits & BIT0) {
        ESP_LOGI(TAG, "Wi-Fi connected");
    } else {
        ESP_LOGW(TAG, "Wi-Fi connect failed; iperf3 commands will refuse to run");
    }
}

/* ------------------------------------------------------------------ */
/* Socket helpers                                                      */
/* ------------------------------------------------------------------ */

static int tcp_connect(const char *host, int port)
{
    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%d", port);
    struct addrinfo hints = {0};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *res = NULL;
    if (getaddrinfo(host, port_str, &hints, &res) != 0 || res == NULL) {
        ESP_LOGE(TAG, "getaddrinfo(%s) failed", host);
        return -1;
    }
    int sock = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        sock = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (sock < 0) {
            continue;
        }
        if (connect(sock, ai->ai_addr, ai->ai_addrlen) == 0) {
            break;
        }
        close(sock);
        sock = -1;
    }
    freeaddrinfo(res);
    if (sock < 0) {
        ESP_LOGE(TAG, "connect to %s:%d failed", host, port);
    }
    return sock;
}

static bool set_sock_timeout(int sock, int seconds)
{
    struct timeval tv = {
        .tv_sec = seconds,
        .tv_usec = 0,
    };
    return setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0 &&
           setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)) == 0;
}

static bool send_all(int sock, const void *data, size_t len)
{
    const uint8_t *p = data;
    while (len > 0) {
        ssize_t n = send(sock, p, len, 0);
        if (n <= 0) {
            return false;
        }
        p += n;
        len -= (size_t)n;
    }
    return true;
}

static bool send_string(int sock, const char *str)
{
    return send_all(sock, str, strlen(str) + 1);
}

/* Read one NUL-terminated string. Returns length without NUL, or -1. */
static int recv_string(int sock, char *buf, size_t cap)
{
    size_t used = 0;
    while (used + 1 < cap) {
        uint8_t chunk[256];
        ssize_t n = recv(sock, chunk, sizeof(chunk), 0);
        if (n <= 0) {
            return -1;
        }
        for (ssize_t i = 0; i < n; i++) {
            if (chunk[i] == 0) {
                buf[used] = 0;
                return (int)used;
            }
            buf[used++] = (char)chunk[i];
        }
    }
    buf[used] = 0;
    return (int)used;
}

static bool send_state(int sock, int state)
{
    char json[32];
    snprintf(json, sizeof(json), "{\"state\":%d}", state);
    return send_string(sock, json);
}

static int recv_state(int sock)
{
    char buf[128];
    if (recv_string(sock, buf, sizeof(buf)) < 0) {
        return -1;
    }
    const char *p = strstr(buf, "\"state\"");
    if (!p) {
        return -1;
    }
    p = strchr(p, ':');
    if (!p) {
        return -1;
    }
    return atoi(p + 1);
}

/* ------------------------------------------------------------------ */
/* Test engine                                                         */
/* ------------------------------------------------------------------ */

typedef struct {
    const char *host;
    int port;
    int duration_s;
    int interval_s;
    int parallel;
    bool reverse;
    int len;
} iperf3_opts_t;

typedef struct {
    int sock;
    volatile uint64_t bytes;
    volatile bool done;
    int64_t deadline_us;
    const uint8_t *block;
    int block_len;
} stream_t;

static void forward_task(void *arg)
{
    stream_t *st = arg;
    while (esp_timer_get_time() < st->deadline_us) {
        if (!send_all(st->sock, st->block, (size_t)st->block_len)) {
            break;
        }
        st->bytes += (uint64_t)st->block_len;
    }
    st->done = true;
    vTaskDelete(NULL);
}

static void reverse_task(void *arg)
{
    stream_t *st = arg;
    uint8_t scratch[RECV_SCRATCH];
    while (esp_timer_get_time() < st->deadline_us) {
        ssize_t n = recv(st->sock, scratch, sizeof(scratch), 0);
        if (n <= 0) {
            break;
        }
        st->bytes += (uint64_t)n;
    }
    st->done = true;
    vTaskDelete(NULL);
}

static void make_cookie(char *buf, size_t len)
{
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i + 1 < len; i++) {
        buf[i] = hex[(esp_random() >> ((i % 4) * 4)) & 0xF];
    }
    buf[len - 1] = 0;
}

static esp_err_t run_test(const iperf3_opts_t *opts)
{
    int ctrl = tcp_connect(opts->host, opts->port);
    if (ctrl < 0) {
        return ESP_FAIL;
    }
    set_sock_timeout(ctrl, 15);
    int one = 1;
    setsockopt(ctrl, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

    char cookie[33];
    make_cookie(cookie, sizeof(cookie));
    if (!send_string(ctrl, cookie)) {
        ESP_LOGE(TAG, "cookie send failed");
        goto fail;
    }
    uint8_t ver_buf[4];
    size_t got = 0;
    while (got < 4) {
        ssize_t n = recv(ctrl, ver_buf + got, 4 - got, 0);
        if (n <= 0) {
            ESP_LOGE(TAG, "protocol version read failed");
            goto fail;
        }
        got += (size_t)n;
    }
    int32_t version = (int32_t)(ver_buf[0] | (ver_buf[1] << 8) |
                                (ver_buf[2] << 16) | (ver_buf[3] << 24));
    ESP_LOGI(TAG, "server protocol version %d", version);
    if (version <= 0) {
        ESP_LOGE(TAG, "bad protocol version");
        goto fail;
    }

    char params[512];
    snprintf(params, sizeof(params),
             "{\"tcp\":true,\"omit\":0,\"time\":%d,\"bandwidth\":0,\"block\":0,"
             "\"mss\":0,\"window\":0,\"nodelay\":true,\"reverse\":%s,\"parallel\":%d,"
             "\"len\":%d,\"num\":0,\"interval\":%d,\"units\":\"Mb\",\"json\":\"summary\","
             "\"socket_bufsize\":0,\"reportstyle\":1,\"logfile\":\"\"}",
             opts->duration_s, opts->reverse ? "true" : "false", opts->parallel,
             opts->len, opts->interval_s);
    if (!send_string(ctrl, params)) {
        ESP_LOGE(TAG, "parameter send failed");
        goto fail;
    }

    int state = recv_state(ctrl);
    if (state != IPERF3_STATE_TEST_STARTED) {
        ESP_LOGE(TAG, "expected state 4 (TEST_STARTED), got %d", state);
        goto fail;
    }

    stream_t streams[MAX_STREAMS];
    memset(streams, 0, sizeof(streams));
    uint8_t *block = malloc((size_t)opts->len);
    if (!block) {
        ESP_LOGE(TAG, "block buffer allocation failed");
        goto fail;
    }
    for (int i = 0; i < opts->len; i++) {
        block[i] = (uint8_t)(i & 0xFF);
    }

    for (int i = 0; i < opts->parallel; i++) {
        int sock = tcp_connect(opts->host, opts->port);
        if (sock < 0) {
            ESP_LOGE(TAG, "stream %d connect failed", i);
            free(block);
            goto fail;
        }
        set_sock_timeout(sock, 15);
        setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
        if (!send_string(sock, cookie)) {
            ESP_LOGE(TAG, "stream %d cookie send failed", i);
            close(sock);
            free(block);
            goto fail;
        }
        streams[i].sock = sock;
        streams[i].block = block;
        streams[i].block_len = opts->len;
    }

    state = recv_state(ctrl);
    if (state != IPERF3_STATE_EXCHANGE_TEST_RESULTS) {
        ESP_LOGE(TAG, "expected state 3 (EXCHANGE_TEST_RESULTS), got %d", state);
        free(block);
        goto fail;
    }

    int64_t start_us = esp_timer_get_time();
    int64_t deadline_us = start_us + (int64_t)opts->duration_s * 1000000;
    for (int i = 0; i < opts->parallel; i++) {
        streams[i].deadline_us = deadline_us;
        streams[i].done = false;
        streams[i].bytes = 0;
        BaseType_t ok = xTaskCreate(opts->reverse ? reverse_task : forward_task,
                                    "iperf3-stream", 4096, &streams[i], 5, NULL);
        if (ok != pdPASS) {
            ESP_LOGE(TAG, "stream %d task create failed", i);
            free(block);
            goto fail;
        }
    }

    uint64_t last_total = 0;
    int64_t last_report_us = start_us;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(opts->interval_s * 1000));
        uint64_t total = 0;
        int running = 0;
        for (int i = 0; i < opts->parallel; i++) {
            total += streams[i].bytes;
            if (!streams[i].done) {
                running++;
            }
        }
        int64_t now = esp_timer_get_time();
        double elapsed = (double)(now - last_report_us) / 1e6;
        if (elapsed > 0.0) {
            printf("[%5.2f] %llu-%llu bytes  %.2f Mbit/s (streams %d)\n",
                   (double)(now - start_us) / 1e6,
                   (unsigned long long)last_total, (unsigned long long)total,
                   (double)(total - last_total) * 8.0 / (elapsed * 1e6),
                   running);
        }
        last_total = total;
        last_report_us = now;
        if (running == 0 || now >= deadline_us) {
            break;
        }
    }
    for (int i = 0; i < opts->parallel; i++) {
        close(streams[i].sock);
    }
    free(block);

    uint64_t total = 0;
    for (int i = 0; i < opts->parallel; i++) {
        total += streams[i].bytes;
    }
    double dur = (double)(esp_timer_get_time() - start_us) / 1e6;
    printf("[SUM] %llu bytes in %.2f s  %.2f Mbit/s (%s)\n",
           (unsigned long long)total, dur,
           dur > 0.0 ? (double)total * 8.0 / (dur * 1e6) : 0.0,
           opts->reverse ? "receiver" : "sender");

    if (!send_state(ctrl, IPERF3_STATE_EXCHANGE_RESULTS)) {
        ESP_LOGE(TAG, "state 5 send failed");
        close(ctrl);
        return ESP_FAIL;
    }
    char *results = malloc(RESULTS_CAP);
    if (!results) {
        ESP_LOGE(TAG, "results buffer allocation failed");
        close(ctrl);
        return ESP_FAIL;
    }
    if (recv_string(ctrl, results, RESULTS_CAP) < 0) {
        ESP_LOGE(TAG, "results read failed");
        free(results);
        close(ctrl);
        return ESP_FAIL;
    }
    printf("server results:\n%s\n", results);
    free(results);
    send_state(ctrl, IPERF3_STATE_DONE);
    send_string(ctrl, "IPERF_DONE");
    close(ctrl);
    return ESP_OK;

fail:
    send_state(ctrl, IPERF3_STATE_ERROR);
    close(ctrl);
    return ESP_FAIL;
}

/* ------------------------------------------------------------------ */
/* ------------------------------------------------------------------ */
/* Console command                                                     */
/* ------------------------------------------------------------------ */

static int iperf3_cmd(int argc, char **argv)
{
    iperf3_opts_t opts = {
        .host = CONFIG_IPERF3_SERVER_HOST,
        .port = CONFIG_IPERF3_SERVER_PORT,
        .duration_s = CONFIG_IPERF3_DURATION_S,
        .interval_s = CONFIG_IPERF3_INTERVAL_S,
        .parallel = CONFIG_IPERF3_PARALLEL,
        .reverse = false,
        .len = CONFIG_IPERF3_BLOCK_LEN,
    };
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
            opts.host = argv[++i];
        } else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            opts.port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            opts.duration_s = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-i") == 0 && i + 1 < argc) {
            opts.interval_s = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-P") == 0 && i + 1 < argc) {
            opts.parallel = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-R") == 0) {
            opts.reverse = true;
        } else if (strcmp(argv[i], "-l") == 0 && i + 1 < argc) {
            opts.len = atoi(argv[++i]);
        } else {
            printf("unknown option: %s\n", argv[i]);
            return 1;
        }
    }
    if (!wifi_connected) {
        printf("Wi-Fi not connected; run after association or fix SSID/password\n");
        return 1;
    }
    if (opts.port < 1 || opts.port > 65535 || opts.duration_s < 1 ||
        opts.duration_s > 3600 || opts.interval_s < 1 || opts.interval_s > 60 ||
        opts.parallel < 1 || opts.parallel > MAX_STREAMS || opts.len < MIN_LEN ||
        opts.len > MAX_LEN) {
        printf("invalid options: port 1-65535, -t 1-3600, -i 1-60, -P 1-%d, -l %d-%d\n",
               MAX_STREAMS, MIN_LEN, MAX_LEN);
        return 1;
    }
    ESP_LOGI(TAG, "iperf3: %s:%d t=%ds i=%ds P=%d %s len=%d",
             opts.host, opts.port, opts.duration_s, opts.interval_s, opts.parallel,
             opts.reverse ? "reverse" : "forward", opts.len);
    return run_test(&opts) == ESP_OK ? 0 : 1;
}

void app_main(void)
{
    wifi_init();

    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "iperf3>";
    repl_config.max_cmdline_length = 256;
    esp_console_dev_usb_serial_jtag_config_t dev_config =
        ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    esp_console_repl_t *repl = NULL;
    ESP_ERROR_CHECK(esp_console_new_repl_usb_serial_jtag(&dev_config, &repl_config, &repl));

    esp_console_register_help_command();
    const esp_console_cmd_t cmd = {
        .command = "iperf3",
        .help = "iperf3 [-c host] [-p port] [-t seconds] [-i interval] "
                "[-P streams] [-R] [-l bytes]",
        .hint = NULL,
        .func = &iperf3_cmd,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));

    ESP_ERROR_CHECK(esp_console_start_repl(repl));
    ESP_LOGI(TAG, "iperf3-client ready (console on USB-Serial-JTAG)");
}
