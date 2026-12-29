#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netdb.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "driver/uart.h"
#include "esp_event.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#define TAG "ax25-decode"

#define AX25_ADDR_LEN 7
#define AX25_MAX_DIGIS 8
#define AX25_PAYLOAD_MAX 255
#define KISS_MAX_FRAME 512
#define KISS_FEND 0xC0
#define KISS_TFESC 0xDB
#define KISS_TFEND 0xDC
#define KISS_TFESC2 0xDD
#define APRS_UI_CONTROL 0x03
#define APRS_UI_PID 0xF0
#define APRS_RECONNECT_DELAY_MS 5000

typedef enum {
    AX25_OK = 0,
    AX25_ERR_TOO_SHORT = -1,
    AX25_ERR_ADDRESS_TRUNCATED = -2,
    AX25_ERR_TOO_MANY_DIGIS = -3,
} ax25_err_t;

typedef struct {
    char src[10];
    char dst[10];
    char digis[8][10];
    uint8_t num_digis;
    uint8_t control;
    uint8_t pid;
    char payload[256];
    size_t payload_len;
} decoded_frame_t;

static void decode_address(const uint8_t *addr, char *out)
{
    char call[7];
    for (int i = 0; i < 6; i++) {
        call[i] = (char)(addr[i] >> 1);
    }
    size_t len = 6;
    while (len > 0 && call[len - 1] == ' ') {
        len--;
    }
    uint8_t ssid = (uint8_t)((addr[6] & 0x1E) >> 1);
    if (ssid != 0) {
        snprintf(out, 10, "%.*s-%u", (int)len, call, (unsigned)ssid);
    } else {
        snprintf(out, 10, "%.*s", (int)len, call);
    }
}

ax25_err_t ax25_decode(const uint8_t *frame, size_t len, decoded_frame_t *out)
{
    memset(out, 0, sizeof(*out));
    if (len < 2 * AX25_ADDR_LEN + 2) {
        return AX25_ERR_TOO_SHORT;
    }
    decode_address(frame, out->dst);
    decode_address(frame + AX25_ADDR_LEN, out->src);
    size_t offset = 2 * AX25_ADDR_LEN;
    if ((frame[offset - 1] & 0x01) == 0) {
        while (1) {
            if (offset + AX25_ADDR_LEN > len - 2) {
                return AX25_ERR_ADDRESS_TRUNCATED;
            }
            if (out->num_digis >= AX25_MAX_DIGIS) {
                return AX25_ERR_TOO_MANY_DIGIS;
            }
            decode_address(frame + offset, out->digis[out->num_digis]);
            out->num_digis++;
            offset += AX25_ADDR_LEN;
            if (frame[offset - 1] & 0x01) {
                break;
            }
        }
    }
    out->control = frame[offset++];
    out->pid = frame[offset++];
    size_t remaining = len - offset;
    if (remaining > AX25_PAYLOAD_MAX) {
        remaining = AX25_PAYLOAD_MAX;
    }
    memcpy(out->payload, frame + offset, remaining);
    out->payload[remaining] = '\0';
    out->payload_len = remaining;
    return AX25_OK;
}

typedef enum {
    KISS_WAIT_FEND,
    KISS_IN_FRAME,
    KISS_ESCAPE,
} kiss_state_t;

typedef void (*kiss_frame_cb_t)(const uint8_t *frame, size_t len, void *ctx);

typedef enum {
    KISS_FEED_OK = 0,
    KISS_FEED_OVERFLOW,
    KISS_FEED_BAD_ESCAPE,
} kiss_feed_result_t;

typedef struct {
    uint8_t buf[KISS_MAX_FRAME];
    size_t len;
    kiss_state_t state;
} kiss_parser_t;

static kiss_feed_result_t kiss_append(kiss_parser_t *parser, uint8_t byte)
{
    if (parser->len >= sizeof(parser->buf)) {
        parser->len = 0;
        parser->state = KISS_WAIT_FEND;
        return KISS_FEED_OVERFLOW;
    }
    parser->buf[parser->len++] = byte;
    return KISS_FEED_OK;
}

kiss_feed_result_t kiss_feed_byte(kiss_parser_t *parser, uint8_t byte,
                                  kiss_frame_cb_t cb, void *ctx)
{
    if (parser->state == KISS_WAIT_FEND) {
        if (byte == KISS_FEND) {
            parser->state = KISS_IN_FRAME;
            parser->len = 0;
        }
        return KISS_FEED_OK;
    }
    if (byte == KISS_FEND) {
        if (parser->len > 0 && cb != NULL) {
            cb(parser->buf, parser->len, ctx);
        }
        parser->len = 0;
        parser->state = KISS_IN_FRAME;
        return KISS_FEED_OK;
    }
    if (parser->state == KISS_ESCAPE) {
        parser->state = KISS_IN_FRAME;
        if (byte == KISS_TFEND) {
            return kiss_append(parser, KISS_FEND);
        }
        if (byte == KISS_TFESC2) {
            return kiss_append(parser, KISS_TFESC);
        }
        parser->len = 0;
        parser->state = KISS_WAIT_FEND;
        return KISS_FEED_BAD_ESCAPE;
    }
    if (byte == KISS_TFESC) {
        parser->state = KISS_ESCAPE;
        return KISS_FEED_OK;
    }
    return kiss_append(parser, byte);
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

static bool set_sock_timeout(int sock, int seconds)
{
    struct timeval tv = {
        .tv_sec = seconds,
        .tv_usec = 0,
    };
    return setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0 &&
           setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)) == 0;
}

static int aprs_sock = -1;
static SemaphoreHandle_t aprs_mutex;

static int aprs_snapshot_sock(void)
{
    if (xSemaphoreTake(aprs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return -1;
    }
    int sock = aprs_sock;
    xSemaphoreGive(aprs_mutex);
    return sock;
}

static void aprs_close_if(int sock)
{
    if (xSemaphoreTake(aprs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return;
    }
    if (aprs_sock == sock) {
        close(sock);
        aprs_sock = -1;
    }
    xSemaphoreGive(aprs_mutex);
}

static uint32_t aprs_passcode(void)
{
    if (CONFIG_AX25_PASSCODE != 0) {
        return (uint32_t)CONFIG_AX25_PASSCODE;
    }
    /* Standard APRS passcode: fold the first six callsign
     * characters (uppercased, space-padded) into the hash. */
    uint32_t hash = 0xFFFFFFFFu;
    size_t call_len = strlen(CONFIG_AX25_CALLSIGN);
    for (int i = 0; i < 6; i++) {
        char c = ((size_t)i < call_len)
                     ? (char)toupper((unsigned char)CONFIG_AX25_CALLSIGN[i])
                     : ' ';
        hash = hash * 31u + (uint32_t)(unsigned char)c;
    }
    return (hash & 0x7FFFFFFFu) % 6769u;
}

static bool aprs_connect_and_login(void)
{
    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%d", CONFIG_AX25_IS_PORT);
    struct addrinfo hints = {0};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *res = NULL;
    if (getaddrinfo(CONFIG_AX25_IS_HOST, port_str, &hints, &res) != 0 || res == NULL) {
        ESP_LOGW(TAG, "APRS-IS getaddrinfo(%s) failed", CONFIG_AX25_IS_HOST);
        return false;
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
        ESP_LOGW(TAG, "APRS-IS connect to %s:%d failed", CONFIG_AX25_IS_HOST,
                 CONFIG_AX25_IS_PORT);
        return false;
    }
    set_sock_timeout(sock, 5);
    int one = 1;
    setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    char login[128];
    int login_len = snprintf(login, sizeof(login), "user %s pass %lu vers ESP32-AX25 1.0\r\n",
                             CONFIG_AX25_CALLSIGN, (unsigned long)aprs_passcode());
    if (login_len <= 0 || !send_all(sock, login, (size_t)login_len)) {
        ESP_LOGW(TAG, "APRS-IS login send failed");
        close(sock);
        return false;
    }
    char welcome[256];
    size_t used = 0;
    while (used + 1 < sizeof(welcome)) {
        uint8_t byte;
        ssize_t n = recv(sock, &byte, 1, 0);
        if (n <= 0) {
            break;
        }
        if (byte == '\n') {
            break;
        }
        if (byte != '\r') {
            welcome[used++] = (char)byte;
        }
    }
    welcome[used] = '\0';
    if (used == 0) {
        ESP_LOGW(TAG, "APRS-IS welcome line missing");
        close(sock);
        return false;
    }
    ESP_LOGI(TAG, "APRS-IS welcome: %s", welcome);
    if (xSemaphoreTake(aprs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        close(sock);
        return false;
    }
    aprs_sock = sock;
    xSemaphoreGive(aprs_mutex);
    return true;
}

static void aprs_task(void *arg)
{
    (void)arg;
    while (1) {
        if (aprs_snapshot_sock() < 0) {
            if (!aprs_connect_and_login()) {
                vTaskDelay(pdMS_TO_TICKS(APRS_RECONNECT_DELAY_MS));
                continue;
            }
        }
        int sock = aprs_snapshot_sock();
        if (sock < 0) {
            continue;
        }
        uint8_t buf[256];
        ssize_t n = recv(sock, buf, sizeof(buf), 0);
        if (n > 0) {
            ESP_LOGD(TAG, "APRS-IS received %d bytes", (int)n);
            continue;
        }
        if (n == 0) {
            ESP_LOGW(TAG, "APRS-IS connection closed by server");
            aprs_close_if(sock);
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            continue;
        }
        ESP_LOGW(TAG, "APRS-IS recv failed: %d", errno);
        aprs_close_if(sock);
    }
}

static bool aprs_forward_line(const char *line)
{
    if (xSemaphoreTake(aprs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return false;
    }
    int sock = aprs_sock;
    if (sock < 0) {
        xSemaphoreGive(aprs_mutex);
        return false;
    }
    bool ok = send_all(sock, line, strlen(line));
    if (!ok) {
        /* The APRS task owns socket teardown; flag it dead so it
         * reconnects instead of racing on a closed descriptor. */
        aprs_sock = -1;
    }
    xSemaphoreGive(aprs_mutex);
    return ok;
}

static void handle_kiss_frame(const uint8_t *frame, size_t len, void *ctx)
{
    (void)ctx;
    if (len == 0) {
        return;
    }
    if (frame[0] != 0x00) {
        ESP_LOGD(TAG, "KISS command 0x%02x ignored", frame[0]);
        return;
    }
    if (len < 2) {
        ESP_LOGW(TAG, "KISS data frame without AX.25 payload");
        return;
    }
    decoded_frame_t decoded;
    ax25_err_t err = ax25_decode(frame + 1, len - 1, &decoded);
    if (err != AX25_OK) {
        ESP_LOGW(TAG, "AX.25 decode failed: %d (len %zu)", (int)err, len - 1);
        return;
    }
    if (decoded.control != APRS_UI_CONTROL || decoded.pid != APRS_UI_PID) {
        ESP_LOGD(TAG, "non-UI frame dropped: control 0x%02x pid 0x%02x",
                 decoded.control, decoded.pid);
        return;
    }
    char digis_str[80];
    if (decoded.num_digis == 0) {
        snprintf(digis_str, sizeof(digis_str), "-");
    } else {
        size_t pos = 0;
        for (int i = 0; i < decoded.num_digis; i++) {
            int n = snprintf(digis_str + pos, sizeof(digis_str) - pos, "%s%s",
                             i == 0 ? "" : ",", decoded.digis[i]);
            if (n < 0 || (size_t)n >= sizeof(digis_str) - pos) {
                break;
            }
            pos += (size_t)n;
        }
    }
    ESP_LOGI(TAG, "APRS %s>%s via %s: %s", decoded.src, decoded.dst, digis_str,
             decoded.payload);
#if CONFIG_AX25_FORWARD
    char line[512];
    size_t pos = 0;
    int n = snprintf(line + pos, sizeof(line) - pos, "%s>%s", decoded.src,
                     decoded.dst);
    if (n > 0) {
        pos += (size_t)n;
    }
    for (int i = 0; i < decoded.num_digis; i++) {
        n = snprintf(line + pos, sizeof(line) - pos, ",%s", decoded.digis[i]);
        if (n > 0) {
            pos += (size_t)n;
        }
    }
    n = snprintf(line + pos, sizeof(line) - pos, ":%s\r\n", decoded.payload);
    if (n > 0) {
        pos += (size_t)n;
    }
    if (pos < sizeof(line) && !aprs_forward_line(line)) {
        ESP_LOGD(TAG, "APRS-IS not connected, packet not forwarded");
    }
#endif
}

static bool wifi_connected_flag;
static EventGroupHandle_t wifi_events;

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGW(TAG, "Wi-Fi disconnected, retrying");
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        wifi_connected_flag = true;
        xEventGroupSetBits(wifi_events, BIT0);
    }
}

static void wifi_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    } else {
        ESP_ERROR_CHECK(err);
    }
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
    strlcpy((char *)wifi_cfg.sta.ssid, CONFIG_AX25_WIFI_SSID,
            sizeof(wifi_cfg.sta.ssid));
    strlcpy((char *)wifi_cfg.sta.password, CONFIG_AX25_WIFI_PASSWORD,
            sizeof(wifi_cfg.sta.password));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    xEventGroupWaitBits(wifi_events, BIT0, pdTRUE, pdFALSE, pdMS_TO_TICKS(20000));
    if (wifi_connected_flag) {
        ESP_LOGI(TAG, "Wi-Fi connected");
    } else {
        ESP_LOGW(TAG, "Wi-Fi not connected yet; APRS-IS retries continue");
    }
}

static void uart_init(void)
{
    uart_config_t cfg = {
        .baud_rate = CONFIG_AX25_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 2048, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_AX25_UART_TX_GPIO,
                                 CONFIG_AX25_UART_RX_GPIO, UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));
}

static void uart_task(void *arg)
{
    (void)arg;
    kiss_parser_t parser = {
        .len = 0,
        .state = KISS_WAIT_FEND,
    };
    while (1) {
        uint8_t byte;
        if (uart_read_bytes(UART_NUM_1, &byte, 1, pdMS_TO_TICKS(100)) != 1) {
            continue;
        }
        kiss_feed_result_t result = kiss_feed_byte(&parser, byte, handle_kiss_frame, NULL);
        if (result == KISS_FEED_OVERFLOW) {
            ESP_LOGW(TAG, "KISS frame overflow, dropped");
        } else if (result == KISS_FEED_BAD_ESCAPE) {
            ESP_LOGW(TAG, "KISS bad escape, frame dropped");
        }
    }
}

void app_main(void)
{
    wifi_init();
    uart_init();
    aprs_mutex = xSemaphoreCreateMutex();
    if (aprs_mutex == NULL) {
        ESP_LOGE(TAG, "APRS mutex creation failed");
        return;
    }
    ESP_ERROR_CHECK(xTaskCreate(aprs_task, "aprs-is", 6144, NULL, 5, NULL));
    ESP_ERROR_CHECK(xTaskCreate(uart_task, "uart-kiss", 4096, NULL, 5, NULL));
    ESP_LOGI(TAG, "ax25-decode ready (UART1 %d baud, RX GPIO %d)",
             CONFIG_AX25_UART_BAUD, CONFIG_AX25_UART_RX_GPIO);
}
