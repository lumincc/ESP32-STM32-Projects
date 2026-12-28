#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "wifi_rssi";

#define HTTP_PORT 80
#define MAX_APS 32
#define CALIB_DURATION_MS 10000
#define CALIB_SAMPLE_MS 1000
#define P0_DBM -40.0f

static wifi_ap_record_t ap_list[MAX_APS];
static int ap_count = 0;
static float path_loss_n = 3.0f;

static float estimate_distance(int8_t rssi)
{
    return powf(10.0f, (P0_DBM - rssi) / (10.0f * path_loss_n));
}

static int run_scan(void)
{
    wifi_scan_config_t scan_config = {0};
    if (esp_wifi_scan_start(&scan_config, true) != ESP_OK) {
        ESP_LOGW(TAG, "Scan failed");
        return 0;
    }
    uint16_t num = 0;
    if (esp_wifi_scan_get_ap_num(&num) != ESP_OK || num == 0) {
        ap_count = 0;
        return 0;
    }
    if (num > MAX_APS) {
        num = MAX_APS;
    }
    uint16_t got = num;
    if (esp_wifi_scan_get_ap_records(&got, ap_list) != ESP_OK) {
        ap_count = 0;
        return 0;
    }
    ap_count = got;
    return ap_count;
}

static void calibrate(void)
{
    int samples = 0;
    int sum_rssi = 0;
    int elapsed = 0;
    while (elapsed < CALIB_DURATION_MS) {
        int n = run_scan();
        if (n > 0) {
            int best = ap_list[0].rssi;
            for (int i = 1; i < n; i++) {
                if (ap_list[i].rssi > best) {
                    best = ap_list[i].rssi;
                }
            }
            sum_rssi += best;
            samples++;
            ESP_LOGI(TAG, "Calib sample %d: strongest RSSI %d dBm",
                     samples, best);
        }
        elapsed += CALIB_SAMPLE_MS;
        vTaskDelay(pdMS_TO_TICKS(CALIB_SAMPLE_MS));
    }
    if (samples == 0) {
        ESP_LOGW(TAG, "Calibration skipped: no APs seen; using n=3.0");
        return;
    }
    float avg_rssi = (float)sum_rssi / samples;
    float d = (float)CONFIG_WIFI_RSSI_CALIB_DISTANCE_M;
    if (d > 1.0f) {
        path_loss_n = (P0_DBM - avg_rssi) / (10.0f * log10f(d));
        if (path_loss_n < 1.5f) {
            path_loss_n = 1.5f;
        }
        if (path_loss_n > 6.0f) {
            path_loss_n = 6.0f;
        }
    }
    ESP_LOGI(TAG, "Calibration done: avg RSSI %.1f dBm at %d m -> "
             "path-loss exponent n=%.2f", avg_rssi, CONFIG_WIFI_RSSI_CALIB_DISTANCE_M,
             path_loss_n);
}

static void scan_task(void *param)
{
    (void)param;
    calibrate();
    while (1) {
        int n = run_scan();
        for (int i = 0; i < n; i++) {
            ESP_LOGI(TAG, "AP %s BSSID %02X:%02X:%02X:%02X:%02X:%02X "
                     "RSSI %d dBm est %.1f m",
                     ap_list[i].ssid, ap_list[i].bssid[0],
                     ap_list[i].bssid[1], ap_list[i].bssid[2],
                     ap_list[i].bssid[3], ap_list[i].bssid[4],
                     ap_list[i].bssid[5], ap_list[i].rssi,
                     estimate_distance(ap_list[i].rssi));
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_WIFI_RSSI_SCAN_INTERVAL_MS));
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
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = INADDR_ANY,
        .sin_port = htons(HTTP_PORT),
    };
    if (bind(listen_sock, (struct sockaddr *)&addr,
             sizeof(addr)) != 0 ||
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
        char req[256] = {0};
        int r = read(client, req, sizeof(req) - 1);
        (void)r;
        char page[4096];
        int off = snprintf(page, sizeof(page),
                           "<html><body><h1>WiFi RSSI</h1>"
                           "<p>Path-loss exponent n=%.2f, P0=%.0f dBm at 1 m</p>"
                           "<table border=1>"
                           "<tr><th>SSID</th><th>BSSID</th><th>RSSI</th>"
                           "<th>Est. distance</th></tr>", path_loss_n,
                           P0_DBM);
        for (int i = 0; i < ap_count && off < (int)sizeof(page) - 200;
             i++) {
            off += snprintf(page + off, sizeof(page) - off,
                            "<tr><td>%s</td><td>%02X:%02X:%02X:%02X:%02X:%02X</td>"
                            "<td>%d dBm</td><td>%.1f m</td></tr>",
                            ap_list[i].ssid, ap_list[i].bssid[0],
                            ap_list[i].bssid[1], ap_list[i].bssid[2],
                            ap_list[i].bssid[3], ap_list[i].bssid[4],
                            ap_list[i].bssid[5], ap_list[i].rssi,
                            estimate_distance(ap_list[i].rssi));
        }
        off += snprintf(page + off, sizeof(page) - off,
                        "</table></body></html>");
        char header[128];
        int hlen = snprintf(header, sizeof(header),
                            "HTTP/1.0 200 OK\r\nContent-Type: text/html\r\n"
                            "Content-Length: %d\r\n\r\n", off);
        (void)write(client, header, hlen);
        (void)write(client, page, off);
        close(client);
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    esp_netif_inherent_config_t ap_cfg =
        ESP_NETIF_INHERENT_DEFAULT_WIFI_AP();
    esp_netif_create_wifi(WIFI_IF_AP, &ap_cfg);
    esp_netif_inherent_config_t sta_cfg =
        ESP_NETIF_INHERENT_DEFAULT_WIFI_STA();
    esp_netif_create_wifi(WIFI_IF_STA, &sta_cfg);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    wifi_config_t wifi_cfg = {
        .ap = {
            .ssid = CONFIG_WIFI_RSSI_AP_SSID,
            .password = CONFIG_WIFI_RSSI_AP_PASSWORD,
            .channel = CONFIG_WIFI_RSSI_AP_CHANNEL,
            .authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "APSTA ready: hotspot \"%s\" on channel %d",
             CONFIG_WIFI_RSSI_AP_SSID, CONFIG_WIFI_RSSI_AP_CHANNEL);
    xTaskCreate(scan_task, "scan_task", 4096, NULL, 5, NULL);
    xTaskCreate(http_server_task, "http_server", 4096, NULL, 5, NULL);
}
