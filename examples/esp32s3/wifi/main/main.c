#include <string.h>

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/err.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "wifi_http_get";

static SemaphoreHandle_t ip_sem;
static int retry_count;

static void wifi_event_handler(void *arg, esp_event_base_t base,
                              int32_t event_id, void *event_data)
{
    (void)arg;
    (void)base;
    if (event_id == WIFI_EVENT_STA_DISCONNECTED) {
        retry_count++;
        if (CONFIG_WIFI_MAX_RETRY >= 0 &&
            retry_count > CONFIG_WIFI_MAX_RETRY) {
            ESP_LOGI(TAG, "WiFi connect failed %d times, stop reconnecting",
                     retry_count);
            xSemaphoreGive(ip_sem);
            return;
        }
        ESP_LOGI(TAG, "WiFi disconnected, reconnecting (attempt %d)",
                 retry_count);
        ESP_ERROR_CHECK(esp_wifi_connect());
    } else if (event_id == IP_EVENT_STA_GOT_IP) {
        retry_count = 0;
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xSemaphoreGive(ip_sem);
    }
}

static void http_get_task(void *pv)
{
    (void)pv;
    const struct addrinfo hints = {
        .ai_family = AF_INET,
        .ai_socktype = SOCK_STREAM,
    };
    char request[256];
    snprintf(request, sizeof(request),
             "GET / HTTP/1.0\r\nHost: %s:%s\r\n"
             "User-Agent: esp-idf/1.0 esp32\r\n\r\n",
             CONFIG_WIFI_HTTP_HOST, CONFIG_WIFI_HTTP_PORT);

    while (1) {
        struct addrinfo *res = NULL;
        int err = getaddrinfo(CONFIG_WIFI_HTTP_HOST, CONFIG_WIFI_HTTP_PORT,
                              &hints, &res);
        if (err != 0 || res == NULL) {
            ESP_LOGE(TAG, "DNS lookup failed err=%d", err);
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        struct in_addr *addr =
            &((struct sockaddr_in *)res->ai_addr)->sin_addr;
        ESP_LOGI(TAG, "DNS lookup succeeded. IP=%s", inet_ntoa(*addr));

        int s = socket(res->ai_family, res->ai_socktype, 0);
        if (s < 0) {
            ESP_LOGE(TAG, "Failed to allocate socket");
            freeaddrinfo(res);
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        if (connect(s, res->ai_addr, res->ai_addrlen) != 0) {
            ESP_LOGE(TAG, "Socket connect failed errno=%d", errno);
            close(s);
            freeaddrinfo(res);
            vTaskDelay(pdMS_TO_TICKS(4000));
            continue;
        }
        freeaddrinfo(res);
        ESP_LOGI(TAG, "Connected to %s:%s", CONFIG_WIFI_HTTP_HOST,
                 CONFIG_WIFI_HTTP_PORT);

        if (write(s, request, strlen(request)) < 0) {
            ESP_LOGE(TAG, "Socket send failed");
            close(s);
            vTaskDelay(pdMS_TO_TICKS(4000));
            continue;
        }

        struct timeval timeout = { .tv_sec = 5, .tv_usec = 0 };
        if (setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &timeout,
                       sizeof(timeout)) < 0) {
            ESP_LOGE(TAG, "Failed to set socket receiving timeout");
            close(s);
            vTaskDelay(pdMS_TO_TICKS(4000));
            continue;
        }

        char recv_buf[64];
        int r;
        do {
            memset(recv_buf, 0, sizeof(recv_buf));
            r = read(s, recv_buf, sizeof(recv_buf) - 1);
            for (int i = 0; i < r; i++) {
                putchar(recv_buf[i]);
            }
        } while (r > 0);
        ESP_LOGI(TAG, "Done reading. Last read=%d errno=%d", r, errno);
        close(s);
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    ip_sem = xSemaphoreCreateBinary();

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    esp_netif_inherent_config_t netif_cfg =
        ESP_NETIF_INHERENT_DEFAULT_WIFI_STA();
    esp_netif_create_wifi(WIFI_IF_STA, &netif_cfg);

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                              wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID,
                                              wifi_event_handler, NULL));

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    wifi_config_t wifi_cfg = {
        .ap = {
            .ssid = CONFIG_WIFI_SSID,
            .password = CONFIG_WIFI_PASSWORD,
            .channel = 1,
            .authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));
    ESP_LOGI(TAG, "Connecting to SSID \"%s\" (placeholder config)",
             CONFIG_WIFI_SSID);
    ESP_ERROR_CHECK(esp_wifi_connect());

    if (xSemaphoreTake(ip_sem, pdMS_TO_TICKS(30000)) != pdTRUE) {
        ESP_LOGE(TAG, "WiFi connection timed out — placeholder SSID/password "
                 "or AP unavailable");
        return;
    }
    ESP_LOGI(TAG, "WiFi connected; starting HTTP GET to %s:%s",
             CONFIG_WIFI_HTTP_HOST, CONFIG_WIFI_HTTP_PORT);
    xTaskCreate(http_get_task, "http_get_task", 4096, NULL, 5, NULL);
}
