#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "wifi_obs";

#define HTTP_PORT 80
#define SCAN_TIMEOUT_MS 15000
#define SCAN_POLL_MS 100

typedef struct {
    uint8_t ssid[33];
    uint8_t bssid[6];
    uint8_t channel;
    int8_t rssi;
    wifi_auth_mode_t authmode;
} ap_entry_t;

typedef struct {
    uint32_t generation;
    uint64_t timestamp_ms;
    uint16_t count;
    ap_entry_t aps[CONFIG_OBS_MAX_APS];
} scan_snapshot_t;

static scan_snapshot_t snapshot;
static SemaphoreHandle_t snapshot_mutex;
static volatile bool sta_connected;
static volatile bool scan_done;

static const char INDEX_HTML[] =
    "<!doctype html>\n"
    "<html><head><meta charset=\"utf-8\"><title>WiFi Observatory</title></head>\n"
    "<body>\n"
    "<h1>WiFi Observatory</h1>\n"
    "<p id=\"meta\">loading...</p>\n"
    "<table border=\"1\"><thead><tr><th>SSID</th><th>BSSID</th><th>Channel</th>"
    "<th>RSSI</th><th>Auth mode</th></tr></thead>\n"
    "<tbody id=\"rows\"></tbody></table>\n"
    "<script>\n"
    "function render(d) {\n"
    "  document.getElementById('meta').textContent =\n"
    "    'generation ' + d.generation + ' timestamp_ms ' + d.timestamp_ms +\n"
    "    ' count ' + d.count;\n"
    "  var tb = document.getElementById('rows');\n"
    "  tb.innerHTML = '';\n"
    "  d.aps.forEach(function (ap) {\n"
    "    var tr = document.createElement('tr');\n"
    "    [ap.ssid, ap.bssid, ap.channel, ap.rssi, ap.auth].forEach(function (v) {\n"
    "      var td = document.createElement('td');\n"
    "      td.textContent = v;\n"
    "      tr.appendChild(td);\n"
    "    });\n"
    "    tb.appendChild(tr);\n"
    "  });\n"
    "}\n"
    "function poll() {\n"
    "  fetch('/api/v1/scan').then(function (r) { return r.json(); })\n"
    "    .then(render).catch(function () {});\n"
    "}\n"
    "poll();\n"
    "setInterval(poll, 2000);\n"
    "</script>\n"
    "</body></html>\n";

static const char *auth_name(wifi_auth_mode_t mode)
{
    switch (mode) {
    case WIFI_AUTH_OPEN:
        return "OPEN";
    case WIFI_AUTH_WEP:
        return "WEP";
    case WIFI_AUTH_WPA_PSK:
        return "WPA_PSK";
    case WIFI_AUTH_WPA2_PSK:
        return "WPA2_PSK";
    case WIFI_AUTH_WPA_WPA2_PSK:
        return "WPA_WPA2_PSK";
    case WIFI_AUTH_ENTERPRISE:
        return "WPA2_ENTERPRISE";
    case WIFI_AUTH_WPA3_PSK:
        return "WPA3_PSK";
    case WIFI_AUTH_WPA2_WPA3_PSK:
        return "WPA2_WPA3_PSK";
    case WIFI_AUTH_WAPI_PSK:
        return "WAPI_PSK";
    case WIFI_AUTH_OWE:
        return "OWE";
    case WIFI_AUTH_WPA3_ENT_192:
        return "WPA3_ENT_192";
    case WIFI_AUTH_WPA3_EXT_PSK:
        return "WPA3_EXT_PSK";
    case WIFI_AUTH_WPA3_EXT_PSK_MIXED_MODE:
        return "WPA3_EXT_PSK_MIXED_MODE";
    case WIFI_AUTH_DPP:
        return "DPP";
    case WIFI_AUTH_WPA3_ENTERPRISE:
        return "WPA3_ENTERPRISE";
    case WIFI_AUTH_WPA2_WPA3_ENTERPRISE:
        return "WPA2_WPA3_ENTERPRISE";
    case WIFI_AUTH_WPA_ENTERPRISE:
        return "WPA_ENTERPRISE";
    default:
        return "UNKNOWN";
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id,
                               void *data)
{
    (void)arg;
    (void)base;
    (void)data;
    switch (id) {
    case WIFI_EVENT_SCAN_DONE:
        scan_done = true;
        break;
    case WIFI_EVENT_STA_CONNECTED:
        sta_connected = true;
        ESP_LOGI(TAG, "STA connected");
        break;
    case WIFI_EVENT_STA_DISCONNECTED:
        sta_connected = false;
        ESP_LOGI(TAG, "STA disconnected");
        break;
    default:
        break;
    }
}

static bool wait_scan_done(void)
{
    uint32_t waited = 0;
    while (!scan_done && waited < SCAN_TIMEOUT_MS) {
        vTaskDelay(pdMS_TO_TICKS(SCAN_POLL_MS));
        waited += SCAN_POLL_MS;
    }
    return scan_done;
}

static void scan_task(void *param)
{
    (void)param;
    static wifi_ap_record_t raw[CONFIG_OBS_MAX_APS];
    wifi_scan_config_t cfg = {0};
    while (1) {
        scan_done = false;
        if (esp_wifi_scan_start(&cfg, false) != ESP_OK) {
            ESP_LOGW(TAG, "Scan start failed");
            vTaskDelay(pdMS_TO_TICKS(CONFIG_OBS_SCAN_INTERVAL_MS));
            continue;
        }
        if (!wait_scan_done()) {
            ESP_LOGW(TAG, "Scan timed out");
            vTaskDelay(pdMS_TO_TICKS(CONFIG_OBS_SCAN_INTERVAL_MS));
            continue;
        }
        scan_done = false;
        uint16_t num = 0;
        if (esp_wifi_scan_get_ap_num(&num) != ESP_OK) {
            ESP_LOGW(TAG, "Scan result unavailable");
            vTaskDelay(pdMS_TO_TICKS(CONFIG_OBS_SCAN_INTERVAL_MS));
            continue;
        }
        if (num > CONFIG_OBS_MAX_APS) {
            num = CONFIG_OBS_MAX_APS;
        }
        uint16_t got = num;
        if (esp_wifi_scan_get_ap_records(&got, raw) != ESP_OK) {
            ESP_LOGW(TAG, "Scan records unavailable");
            vTaskDelay(pdMS_TO_TICKS(CONFIG_OBS_SCAN_INTERVAL_MS));
            continue;
        }
        xSemaphoreTake(snapshot_mutex, portMAX_DELAY);
        snapshot.generation++;
        snapshot.timestamp_ms = (uint64_t)(esp_timer_get_time() / 1000);
        snapshot.count = got;
        for (int i = 0; i < got; i++) {
            memcpy(snapshot.aps[i].ssid, raw[i].ssid, sizeof(snapshot.aps[i].ssid));
            snapshot.aps[i].ssid[sizeof(snapshot.aps[i].ssid) - 1] = '\0';
            memcpy(snapshot.aps[i].bssid, raw[i].bssid, sizeof(snapshot.aps[i].bssid));
            snapshot.aps[i].channel = raw[i].primary;
            snapshot.aps[i].rssi = raw[i].rssi;
            snapshot.aps[i].authmode = raw[i].authmode;
        }
        xSemaphoreGive(snapshot_mutex);
        ESP_LOGI(TAG, "Scan %lu complete: %u APs", (unsigned long)snapshot.generation,
                 (unsigned)got);
        vTaskDelay(pdMS_TO_TICKS(CONFIG_OBS_SCAN_INTERVAL_MS));
    }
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

static bool json_append_escaped(char *buf, size_t *off, size_t cap,
                                const uint8_t *text, size_t len)
{
    for (size_t i = 0; i < len && text[i] != '\0'; i++) {
        if (text[i] == '\\') {
            if (!json_append(buf, off, cap, "\\\\")) {
                return false;
            }
        } else if (text[i] == '"') {
            if (!json_append(buf, off, cap, "\\\"")) {
                return false;
            }
        } else if (!json_append(buf, off, cap, "%c", (int)text[i])) {
            return false;
        }
    }
    return true;
}

static char *build_scan_json(void)
{
    scan_snapshot_t copy;
    xSemaphoreTake(snapshot_mutex, portMAX_DELAY);
    memcpy(&copy, &snapshot, sizeof(copy));
    xSemaphoreGive(snapshot_mutex);

    size_t cap = 256 + (size_t)CONFIG_OBS_MAX_APS * 256;
    char *buf = malloc(cap);
    if (!buf) {
        return NULL;
    }
    size_t off = 0;
    bool ok = json_append(buf, &off, cap,
                          "{\"version\":1,\"generation\":%lu,\"timestamp_ms\":%llu,"
                          "\"count\":%u,\"aps\":[",
                          (unsigned long)copy.generation,
                          (unsigned long long)copy.timestamp_ms,
                          (unsigned)copy.count);
    for (int i = 0; ok && i < copy.count; i++) {
        ok = json_append(buf, &off, cap, "%s{\"ssid\":\"", i == 0 ? "" : ",");
        if (ok) {
            ok = json_append_escaped(buf, &off, cap, copy.aps[i].ssid,
                                     sizeof(copy.aps[i].ssid));
        }
        if (ok) {
            ok = json_append(buf, &off, cap,
                             "\",\"bssid\":\"%02X:%02X:%02X:%02X:%02X:%02X\","
                             "\"channel\":%u,\"rssi\":%d,\"auth\":\"%s\"}",
                             copy.aps[i].bssid[0], copy.aps[i].bssid[1],
                             copy.aps[i].bssid[2], copy.aps[i].bssid[3],
                             copy.aps[i].bssid[4], copy.aps[i].bssid[5],
                             (unsigned)copy.aps[i].channel,
                             (int)copy.aps[i].rssi,
                             auth_name(copy.aps[i].authmode));
        }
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

static void send_response(int sock, int status, const char *reason,
                          const char *ctype, const char *body, size_t body_len)
{
    char hdr[256];
    int h = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.0 %d %s\r\nContent-Type: %s\r\n"
                     "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                     status, reason, ctype, body_len);
    if (h > 0) {
        (void)write(sock, hdr, (size_t)h);
    }
    if (body_len > 0) {
        (void)write(sock, body, body_len);
    }
}

static void handle_request(int client)
{
    char req[1024];
    (void)read(client, req, sizeof(req) - 1);
    req[sizeof(req) - 1] = '\0';

    char *sp1 = strchr(req, ' ');
    char *sp2 = sp1 ? strchr(sp1 + 1, ' ') : NULL;
    if (!sp1 || !sp2) {
        static const char not_found[] = "404 Not Found\n";
        send_response(client, 404, "Not Found", "text/plain", not_found,
                      sizeof(not_found) - 1);
        return;
    }
    *sp2 = '\0';
    const char *path = sp1 + 1;

    if (strcmp(path, "/") == 0) {
        send_response(client, 200, "OK", "text/html; charset=utf-8",
                      INDEX_HTML, strlen(INDEX_HTML));
    } else if (strcmp(path, "/api/v1/scan") == 0) {
        char *json = build_scan_json();
        if (!json) {
            static const char err[] = "internal error\n";
            send_response(client, 500, "Internal Server Error", "text/plain",
                          err, sizeof(err) - 1);
            return;
        }
        send_response(client, 200, "OK", "application/json", json,
                      strlen(json));
        free(json);
    } else if (strcmp(path, "/api/v1/status") == 0) {
        uint32_t generation = 0;
        uint16_t count = 0;
        xSemaphoreTake(snapshot_mutex, portMAX_DELAY);
        generation = snapshot.generation;
        count = snapshot.count;
        xSemaphoreGive(snapshot_mutex);
        char body[256];
        int n = snprintf(body, sizeof(body),
                         "{\"version\":1,\"uptime_ms\":%llu,"
                         "\"scan_interval_ms\":%d,\"max_aps\":%d,"
                         "\"last_scan_generation\":%lu,\"last_scan_count\":%u,"
                         "\"sta_connected\":%s}",
                         (unsigned long long)(esp_timer_get_time() / 1000),
                         CONFIG_OBS_SCAN_INTERVAL_MS, CONFIG_OBS_MAX_APS,
                         (unsigned long)generation, (unsigned)count,
                         sta_connected ? "true" : "false");
        if (n > 0) {
            send_response(client, 200, "OK", "application/json", body,
                          (size_t)n);
        }
    } else {
        static const char not_found[] = "404 Not Found\n";
        send_response(client, 404, "Not Found", "text/plain", not_found,
                      sizeof(not_found) - 1);
    }
}

static void http_server_task(void *param)
{
    (void)param;
    int listen_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_sock < 0) {
        ESP_LOGE(TAG, "HTTP socket failed");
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
        ESP_LOGE(TAG, "HTTP bind/listen failed errno=%d", errno);
        close(listen_sock);
        return;
    }
    ESP_LOGI(TAG, "HTTP server listening on port %d", HTTP_PORT);
    while (1) {
        int client = accept(listen_sock, NULL, NULL);
        if (client < 0) {
            continue;
        }
        struct timeval tv = {.tv_sec = 3, .tv_usec = 0};
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        handle_request(client);
        close(client);
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    snapshot_mutex = xSemaphoreCreateMutex();
    if (!snapshot_mutex) {
        ESP_LOGE(TAG, "Mutex creation failed");
        return;
    }
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               wifi_event_handler, NULL));

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    esp_netif_inherent_config_t ap_cfg =
        ESP_NETIF_INHERENT_DEFAULT_WIFI_AP();
    esp_netif_create_wifi(WIFI_IF_AP, &ap_cfg);

    bool sta_configured = CONFIG_OBS_STA_SSID[0] != '\0';
    if (sta_configured) {
        esp_netif_inherent_config_t sta_cfg =
            ESP_NETIF_INHERENT_DEFAULT_WIFI_STA();
        esp_netif_create_wifi(WIFI_IF_STA, &sta_cfg);
    }

    ESP_ERROR_CHECK(esp_wifi_set_mode(sta_configured ? WIFI_MODE_APSTA
                                                     : WIFI_MODE_AP));
    wifi_config_t wifi_cfg = {
        .ap = {
            .ssid = CONFIG_OBS_AP_SSID,
            .password = CONFIG_OBS_AP_PASSWORD,
            .channel = CONFIG_OBS_AP_CHANNEL,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .max_connection = 4,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_cfg));
    if (sta_configured) {
        wifi_config_t sta_cfg = {
            .sta = {
                .ssid = CONFIG_OBS_STA_SSID,
                .password = CONFIG_OBS_STA_PASSWORD,
                .threshold.authmode = CONFIG_OBS_STA_PASSWORD[0] != '\0'
                                          ? WIFI_AUTH_WPA2_PSK
                                          : WIFI_AUTH_OPEN,
            },
        };
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
    }
    ESP_ERROR_CHECK(esp_wifi_start());
    if (sta_configured && esp_wifi_connect() != ESP_OK) {
        ESP_LOGW(TAG, "STA connect failed");
    }
    ESP_LOGI(TAG, "Ready: hotspot \"%s\" on channel %d%s",
             CONFIG_OBS_AP_SSID, CONFIG_OBS_AP_CHANNEL,
             sta_configured ? ", STA joining" : ", AP-only");
    xTaskCreate(scan_task, "scan_task", 8192, NULL, 5, NULL);
    xTaskCreate(http_server_task, "http_server", 8192, NULL, 5, NULL);
}
