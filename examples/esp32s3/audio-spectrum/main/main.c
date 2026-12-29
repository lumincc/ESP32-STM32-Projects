#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/i2s_pdm.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "mbedtls/sha1.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "audio_spectrum";

#define HTTP_PORT 80
#define FFT_BINS (FFT_MAX / 2)
#define FFT_MAX 4096
#define DB_FLOOR (-120.0f)
#define WS_GUID "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

typedef struct {
    uint32_t generation;
    uint64_t timestamp_ms;
    float bins[FFT_BINS];
} spectrum_frame_t;

static spectrum_frame_t spectrum;
static SemaphoreHandle_t spectrum_mutex;
static i2s_chan_handle_t rx_chan;
static uint32_t fft_size = CONFIG_SPECTRUM_FFT_SIZE;
static atomic_int ws_active;

static const char INDEX_HTML[] =
    "<!doctype html>\n"
    "<html><head><meta charset=\"utf-8\"><title>Audio Spectrum</title></head>\n"
    "<body>\n"
    "<h1>Audio Spectrum</h1>\n"
    "<p id=\"meta\">connecting...</p>\n"
    "<canvas id=\"spec\" width=\"960\" height=\"320\" "
    "style=\"background:#111;border:1px solid #444\"></canvas>\n"
    "<script>\n"
    "var ctx = document.getElementById('spec').getContext('2d');\n"
    "function draw(d) {\n"
    "  document.getElementById('meta').textContent =\n"
    "    'generation ' + d.generation + ' timestamp_ms ' + d.timestamp_ms +\n"
    "    ' sample_rate_hz ' + d.sample_rate_hz;\n"
    "  var w = 960, h = 320, bw = w / d.bins.length;\n"
    "  ctx.clearRect(0, 0, w, h);\n"
    "  ctx.fillStyle = '#4af';\n"
    "  d.bins.forEach(function (db, i) {\n"
    "    var v = (db + 120) / 120;\n"
    "    if (v < 0) v = 0;\n"
    "    if (v > 1) v = 1;\n"
    "    var bh = v * h;\n"
    "    ctx.fillRect(i * bw, h - bh, Math.max(1, bw - 1), bh);\n"
    "  });\n"
    "}\n"
    "var ws = new WebSocket('ws://' + location.host + '/ws');\n"
    "ws.onmessage = function (e) { draw(JSON.parse(e.data)); };\n"
    "ws.onclose = function () {\n"
    "  document.getElementById('meta').textContent = 'disconnected';\n"
    "};\n"
    "</script>\n"
    "</body></html>\n";

static bool is_power_of_two(uint32_t n)
{
    return n != 0 && (n & (n - 1)) == 0;
}

static void fft_forward(float *re, float *im, uint32_t n)
{
    for (uint32_t i = 1, j = 0; i < n; i++) {
        uint32_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            float t;
            t = re[i];
            re[i] = re[j];
            re[j] = t;
            t = im[i];
            im[i] = im[j];
            im[j] = t;
        }
    }
    for (uint32_t len = 2; len <= n; len <<= 1) {
        double angle = -2.0 * M_PI / (double)len;
        float wr_step = (float)cos(angle);
        float wi_step = (float)sin(angle);
        uint32_t half = len / 2;
        for (uint32_t base = 0; base < n; base += len) {
            float wr = 1.0f;
            float wi = 0.0f;
            for (uint32_t k = 0; k < half; k++) {
                uint32_t a = base + k;
                uint32_t b = a + half;
                float br = re[b] * wr - im[b] * wi;
                float bi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - br;
                im[b] = im[a] - bi;
                re[a] += br;
                im[a] += bi;
                float next_wr = wr * wr_step - wi * wi_step;
                wi = wr * wi_step + wi * wr_step;
                wr = next_wr;
            }
        }
    }
}

static void capture_task(void *param)
{
    (void)param;
    static int16_t samples[FFT_MAX];
    static float re[FFT_MAX];
    static float im[FFT_MAX];
    uint32_t want_bytes = fft_size * sizeof(int16_t);

    while (1) {
        size_t got = 0;
        while (got < want_bytes) {
            size_t bytes = 0;
            if (i2s_channel_read(rx_chan, (uint8_t *)samples + got,
                                 want_bytes - got, &bytes, 1000) != ESP_OK ||
                bytes == 0) {
                break;
            }
            got += bytes;
        }
        if (got < want_bytes) {
            continue;
        }
        for (uint32_t i = 0; i < fft_size; i++) {
            float hann = 0.5f * (1.0f - (float)cos(2.0 * M_PI * (double)i /
                                                   (double)(fft_size - 1)));
            re[i] = ((float)samples[i] / 32768.0f) * hann;
            im[i] = 0.0f;
        }
        fft_forward(re, im, fft_size);

        spectrum_frame_t frame;
        frame.generation = 0;
        frame.timestamp_ms = (uint64_t)(esp_timer_get_time() / 1000);
        uint32_t reported = fft_size / 2;
        if (reported > FFT_BINS) {
            reported = FFT_BINS;
        }
        for (uint32_t k = 0; k < FFT_BINS; k++) {
            if (k < reported) {
                float mag = sqrtf(re[k] * re[k] + im[k] * im[k]);
                frame.bins[k] = mag > 0.0f ? 20.0f * log10f(mag) : DB_FLOOR;
                if (frame.bins[k] < DB_FLOOR) {
                    frame.bins[k] = DB_FLOOR;
                }
            } else {
                frame.bins[k] = DB_FLOOR;
            }
        }
        xSemaphoreTake(spectrum_mutex, portMAX_DELAY);
        spectrum.generation++;
        spectrum.timestamp_ms = frame.timestamp_ms;
        memcpy(spectrum.bins, frame.bins, sizeof(frame.bins));
        xSemaphoreGive(spectrum_mutex);
    }
}

static bool write_all(int sock, const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    while (len > 0) {
        ssize_t n = write(sock, p, len);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (n == 0) {
            return false;
        }
        p += (size_t)n;
        len -= (size_t)n;
    }
    return true;
}

static bool json_append(char *buf, size_t *off, size_t cap, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf + *off, cap - *off, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= cap - *off) {
        return false;
    }
    *off += (size_t)n;
    return true;
}

static char *build_spectrum_json(const spectrum_frame_t *frame)
{
    size_t cap = 256 + (size_t)FFT_BINS * 16;
    char *buf = malloc(cap);
    if (!buf) {
        return NULL;
    }
    size_t off = 0;
    bool ok = json_append(buf, &off, cap,
                          "{\"version\":1,\"generation\":%lu,"
                          "\"timestamp_ms\":%llu,"
                          "\"sample_rate_hz\":%d,\"bins\":[",
                          (unsigned long)frame->generation,
                          (unsigned long long)frame->timestamp_ms,
                          CONFIG_SPECTRUM_SAMPLE_RATE_HZ);
    for (int k = 0; ok && k < FFT_BINS; k++) {
        ok = json_append(buf, &off, cap, "%s%.2f", k == 0 ? "" : ",", frame->bins[k]);
    }
    if (ok) {
        ok = json_append(buf, &off, cap, "]}");
    }
    if (!ok) {
        free(buf);
        return NULL;
    }
    return buf;
}

static const char *ci_find(const char *hay, const char *needle)
{
    if (*needle == '\0') {
        return hay;
    }
    for (; *hay; hay++) {
        const char *h = hay;
        const char *n = needle;
        while (*h && *n &&
               (char)tolower((unsigned char)*h) == (char)tolower((unsigned char)*n)) {
            h++;
            n++;
        }
        if (*n == '\0') {
            return hay;
        }
    }
    return NULL;
}

static bool ci_contains(const char *hay, const char *needle)
{
    return ci_find(hay, needle) != NULL;
}

static void base64_encode(const uint8_t *in, size_t in_len, char *out)
{
    static const char table[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < in_len; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16;
        if (i + 1 < in_len) {
            v |= (uint32_t)in[i + 1] << 8;
        }
        if (i + 2 < in_len) {
            v |= in[i + 2];
        }
        out[o++] = table[(v >> 18) & 0x3F];
        out[o++] = table[(v >> 12) & 0x3F];
        out[o++] = i + 1 < in_len ? table[(v >> 6) & 0x3F] : '=';
        out[o++] = i + 2 < in_len ? table[v & 0x3F] : '=';
    }
    out[o] = '\0';
}

static bool read_request(int sock, char *buf, size_t cap)
{
    size_t len = 0;
    while (len + 1 < cap) {
        ssize_t n = read(sock, buf + len, cap - 1 - len);
        if (n <= 0) {
            return false;
        }
        len += (size_t)n;
        buf[len] = '\0';
        if (strstr(buf, "\r\n\r\n") != NULL) {
            return true;
        }
    }
    return false;
}

static bool ws_handshake(int sock, const char *req)
{
    const char *key_pos = ci_find(req, "Sec-WebSocket-Key:");
    if (!key_pos) {
        return false;
    }
    const char *value = key_pos + strlen("Sec-WebSocket-Key:");
    while (*value == ' ' || *value == '\t') {
        value++;
    }
    char key[128];
    size_t klen = 0;
    while (value[klen] && value[klen] != '\r' && value[klen] != '\n' &&
           klen + 1 < sizeof(key)) {
        key[klen] = value[klen];
        klen++;
    }
    key[klen] = '\0';
    if (klen == 0) {
        return false;
    }

    char combined[256];
    int clen = snprintf(combined, sizeof(combined), "%s%s", key, WS_GUID);
    if (clen < 0 || (size_t)clen >= sizeof(combined)) {
        return false;
    }
    uint8_t digest[20];
    if (mbedtls_sha1((const unsigned char *)combined, (size_t)clen, digest) != 0) {
        return false;
    }
    char accept[29];
    base64_encode(digest, sizeof(digest), accept);

    char resp[256];
    int n = snprintf(resp, sizeof(resp),
                     "HTTP/1.1 101 Switching Protocols\r\n"
                     "Upgrade: websocket\r\n"
                     "Connection: Upgrade\r\n"
                     "Sec-WebSocket-Accept: %s\r\n\r\n",
                     accept);
    return n > 0 && write_all(sock, resp, (size_t)n);
}

static bool ws_send_text(int sock, const char *payload, size_t len)
{
    uint8_t header[10];
    size_t hlen;
    header[0] = 0x81;
    if (len < 126) {
        header[1] = (uint8_t)len;
        hlen = 2;
    } else if (len < 65536) {
        header[1] = 126;
        header[2] = (uint8_t)(len >> 8);
        header[3] = (uint8_t)len;
        hlen = 4;
    } else {
        header[1] = 127;
        for (int i = 0; i < 8; i++) {
            header[2 + i] = (uint8_t)(len >> (56 - 8 * i));
        }
        hlen = 10;
    }
    return write_all(sock, header, hlen) && write_all(sock, payload, len);
}

static void ws_push_loop(int sock)
{
    uint32_t last_sent = 0;
    while (1) {
        spectrum_frame_t frame;
        xSemaphoreTake(spectrum_mutex, portMAX_DELAY);
        memcpy(&frame, &spectrum, sizeof(frame));
        xSemaphoreGive(spectrum_mutex);
        if (frame.generation != last_sent && frame.generation != 0) {
            char *json = build_spectrum_json(&frame);
            if (!json || !ws_send_text(sock, json, strlen(json))) {
                free(json);
                return;
            }
            free(json);
            last_sent = frame.generation;
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_SPECTRUM_PUSH_INTERVAL_MS));
    }
}

static void send_response(int sock, int status, const char *reason,
                          const char *ctype, const char *body, size_t body_len)
{
    char hdr[256];
    int h = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.0 %d %s\r\nContent-Type: %s\r\n"
                     "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                     status, reason, ctype, body_len);
    if (h > 0) {
        (void)write_all(sock, hdr, (size_t)h);
    }
    if (body_len > 0) {
        (void)write_all(sock, body, body_len);
    }
}

static void ws_client_task(void *param)
{
    int client = (int)(intptr_t)param;
    ws_push_loop(client);
    close(client);
    atomic_store_explicit(&ws_active, 0, memory_order_release);
    vTaskDelete(NULL);
}

static void server_task(void *param)
{
    (void)param;
    int listen_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_sock < 0) {
        ESP_LOGE(TAG, "Socket failed");
        return;
    }
    int one = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = INADDR_ANY,
        .sin_port = htons(HTTP_PORT),
    };
    if (bind(listen_sock, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
        listen(listen_sock, 3) != 0) {
        ESP_LOGE(TAG, "Bind/listen failed errno=%d", errno);
        close(listen_sock);
        return;
    }
    ESP_LOGI(TAG, "HTTP/WebSocket server listening on port %d", HTTP_PORT);
    while (1) {
        int client = accept(listen_sock, NULL, NULL);
        if (client < 0) {
            continue;
        }
        struct timeval tv = {.tv_sec = 3, .tv_usec = 0};
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        char req[4096];
        if (!read_request(client, req, sizeof(req))) {
            close(client);
            continue;
        }
        char *sp1 = strchr(req, ' ');
        char *sp2 = sp1 ? strchr(sp1 + 1, ' ') : NULL;
        if (!sp1 || !sp2) {
            static const char not_found[] = "404 Not Found\n";
            send_response(client, 404, "Not Found", "text/plain", not_found,
                          sizeof(not_found) - 1);
            close(client);
            continue;
        }
        *sp2 = '\0';
        const char *path = sp1 + 1;
        if (strcmp(path, "/ws") == 0 && ci_contains(req, "Upgrade:") &&
            ci_contains(req, "websocket")) {
            if (!atomic_exchange_explicit(&ws_active, 1, memory_order_acq_rel)) {
                if (ws_handshake(client, req)) {
                    /* Hand the socket to its own task so the listener
                     * keeps serving HTTP while the push runs. */
                    if (xTaskCreate(ws_client_task, "ws_client", 4096,
                                    (void *)(intptr_t)client, 5, NULL) != pdPASS) {
                        atomic_store_explicit(&ws_active, 0, memory_order_release);
                        close(client);
                    }
                    continue;
                }
                atomic_store_explicit(&ws_active, 0, memory_order_release);
            } else {
                ESP_LOGW(TAG, "WebSocket client already connected; rejecting");
            }
            close(client);
            continue;
        }
        if (strcmp(path, "/") == 0) {
            send_response(client, 200, "OK", "text/html; charset=utf-8",
                          INDEX_HTML, strlen(INDEX_HTML));
        } else {
            static const char not_found[] = "404 Not Found\n";
            send_response(client, 404, "Not Found", "text/plain", not_found,
                          sizeof(not_found) - 1);
        }
        close(client);
    }
}

static void init_pdm_rx(void)
{
    i2s_chan_config_t chan_cfg =
        I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 2;
    chan_cfg.dma_frame_num = 512;
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, NULL, &rx_chan));

    i2s_pdm_rx_config_t pdm_rx_cfg = {
        .clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(CONFIG_SPECTRUM_SAMPLE_RATE_HZ),
        .slot_cfg = I2S_PDM_RX_SLOT_PCM_FMT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .clk = CONFIG_SPECTRUM_PDM_CLK_GPIO,
            .din = CONFIG_SPECTRUM_PDM_DIN_GPIO,
            .invert_flags = {
                .clk_inv = false,
            },
        },
    };
    ESP_ERROR_CHECK(i2s_channel_init_pdm_rx_mode(rx_chan, &pdm_rx_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(rx_chan));
}

void app_main(void)
{
    if (!is_power_of_two(CONFIG_SPECTRUM_FFT_SIZE)) {
        ESP_LOGW(TAG, "FFT size %d is not a power of two, falling back to 1024",
                 CONFIG_SPECTRUM_FFT_SIZE);
        fft_size = 1024;
    }

    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    spectrum_mutex = xSemaphoreCreateMutex();
    if (!spectrum_mutex) {
        ESP_LOGE(TAG, "Mutex creation failed");
        return;
    }

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    esp_netif_inherent_config_t ap_cfg =
        ESP_NETIF_INHERENT_DEFAULT_WIFI_AP();
    esp_netif_create_wifi(WIFI_IF_AP, &ap_cfg);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    wifi_config_t wifi_cfg = {
        .ap = {
            .ssid = CONFIG_SPECTRUM_AP_SSID,
            .password = CONFIG_SPECTRUM_AP_PASSWORD,
            .channel = CONFIG_SPECTRUM_AP_CHANNEL,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .max_connection = 4,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "Ready: hotspot \"%s\" on channel %d, AP-only",
             CONFIG_SPECTRUM_AP_SSID, CONFIG_SPECTRUM_AP_CHANNEL);

    init_pdm_rx();
    ESP_LOGI(TAG, "PDM RX: CLK %d, DIN %d, %d Hz, FFT %lu",
             CONFIG_SPECTRUM_PDM_CLK_GPIO, CONFIG_SPECTRUM_PDM_DIN_GPIO,
             CONFIG_SPECTRUM_SAMPLE_RATE_HZ, (unsigned long)fft_size);
    xTaskCreate(capture_task, "capture", 8192, NULL, 5, NULL);
    xTaskCreate(server_task, "server", 8192, NULL, 5, NULL);
}
