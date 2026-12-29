#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_heap_caps.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "uart_ota";

#define UART_PORT UART_NUM_1
#define CHUNK 256

typedef struct {
    uint8_t *buf;
    size_t cap;
    size_t head;       /* index of the oldest stored byte */
    size_t count;      /* number of stored bytes */
    uint64_t next_seq; /* sequence number of the next byte to write */
    SemaphoreHandle_t mutex;
    SemaphoreHandle_t data_sem;
} ring_t;

static ring_t ring;
static SemaphoreHandle_t client_mutex;
static int client_sock = -1;
static uint32_t conn_gen = 0;

static void ring_push(const uint8_t *data, size_t len)
{
    xSemaphoreTake(ring.mutex, portMAX_DELAY);
    for (size_t i = 0; i < len; i++) {
        if (ring.count == ring.cap) {
            ring.head = (ring.head + 1) % ring.cap;
            ring.count--;
        }
        ring.buf[(ring.head + ring.count) % ring.cap] = data[i];
        ring.count++;
        ring.next_seq++;
    }
    xSemaphoreGive(ring.mutex);
    xSemaphoreGive(ring.data_sem);
}

/* Read one byte by sequence number; clamps to the oldest stored byte
 * when the requested sequence has already been overwritten. */
static bool ring_get(uint64_t *seq, uint8_t *out)
{
    xSemaphoreTake(ring.mutex, portMAX_DELAY);
    uint64_t oldest = ring.next_seq - ring.count;
    if (*seq < oldest) *seq = oldest;
    if (*seq >= ring.next_seq) {
        xSemaphoreGive(ring.mutex);
        return false;
    }
    size_t offset = (size_t)(*seq - oldest);
    *out = ring.buf[(ring.head + offset) % ring.cap];
    (*seq)++;
    xSemaphoreGive(ring.mutex);
    return true;
}

static void uart_rx_task(void *param)
{
    (void)param;
    uint8_t chunk[CHUNK];
    while (1) {
        int n = uart_read_bytes(UART_PORT, chunk, CHUNK,
                                pdMS_TO_TICKS(100));
        if (n > 0) {
            ring_push(chunk, (size_t)n);
        }
    }
}

static bool get_client(int *sock, uint32_t *gen)
{
    xSemaphoreTake(client_mutex, portMAX_DELAY);
    bool ok = client_sock >= 0;
    if (ok) {
        *sock = client_sock;
        *gen = conn_gen;
    }
    xSemaphoreGive(client_mutex);
    return ok;
}

/* Sends the backlog (oldest first) and then streams live bytes to the
 * connected TCP client. Re-enters wait state when the connection ends. */
static void sender_task(void *param)
{
    (void)param;
    uint32_t active_gen = 0;
    uint64_t cursor = 0;
    while (1) {
        int sock = -1;
        uint32_t gen = 0;
        if (!get_client(&sock, &gen)) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (gen != active_gen) {
            active_gen = gen;
            xSemaphoreTake(ring.mutex, portMAX_DELAY);
            cursor = ring.next_seq - ring.count;
            xSemaphoreGive(ring.mutex);
            ESP_LOGI(TAG, "client connected: replaying %zu backlog bytes",
                     ring.count);
        }
        uint8_t b;
        if (ring_get(&cursor, &b)) {
            ssize_t w = write(sock, &b, 1);
            if (w <= 0) {
                /* Connection died; the tcp_to_uart task owns cleanup.
                 * Fall through to the wait state so a bumped generation
                 * is noticed even while data keeps arriving. */
                int s2;
                uint32_t g2;
                if (!get_client(&s2, &g2) || g2 != active_gen) {
                    ESP_LOGI(TAG, "client gone, waiting for next connection");
                    active_gen = 0;
                }
                vTaskDelay(pdMS_TO_TICKS(50));
            }
        } else {
            /* Caught up: wait for new data or for the connection to end. */
            if (xSemaphoreTake(ring.data_sem, pdMS_TO_TICKS(200)) == pdTRUE) {
                continue;
            }
            int s2;
            uint32_t g2;
            if (!get_client(&s2, &g2) || g2 != active_gen) {
                ESP_LOGI(TAG, "client gone, waiting for next connection");
                active_gen = 0;
            }
        }
    }
}

static void tcp_to_uart_task(void *param)
{
    int sock = (int)(intptr_t)param;
    uint8_t chunk[CHUNK];
    while (1) {
        ssize_t r = read(sock, chunk, sizeof(chunk));
        if (r <= 0) break;
        (void)uart_write_bytes(UART_PORT, (const char *)chunk, (size_t)r);
    }
    xSemaphoreTake(client_mutex, portMAX_DELAY);
    if (client_sock == sock) {
        client_sock = -1;
        conn_gen++;
    }
    xSemaphoreGive(client_mutex);
    close(sock);
    ESP_LOGI(TAG, "client disconnected");
    vTaskDelete(NULL);
}

static void tcp_server_task(void *param)
{
    (void)param;
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls < 0) {
        ESP_LOGE(TAG, "TCP socket failed");
        return;
    }
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = INADDR_ANY,
        .sin_port = htons(CONFIG_UART_OTA_TCP_PORT),
    };
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (bind(ls, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
        listen(ls, 1) != 0) {
        ESP_LOGE(TAG, "TCP bind/listen failed errno=%d", errno);
        close(ls);
        return;
    }
    ESP_LOGI(TAG, "UART bridge listening on TCP port %d",
             CONFIG_UART_OTA_TCP_PORT);
    while (1) {
        int c = accept(ls, NULL, NULL);
        if (c < 0) continue;
        xSemaphoreTake(client_mutex, portMAX_DELAY);
        if (client_sock >= 0) {
            xSemaphoreGive(client_mutex);
            ESP_LOGW(TAG, "rejecting second client while one is connected");
            close(c);
            continue;
        }
        client_sock = c;
        conn_gen++;
        xSemaphoreGive(client_mutex);
        xTaskCreate(tcp_to_uart_task, "tcp2uart", 4096,
                    (void *)(intptr_t)c, 5, NULL);
    }
}

static bool wifi_connected = false;

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id,
                               void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGW(TAG, "WiFi disconnected, retrying");
        wifi_connected = false;
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "got IP " IPSTR, IP2STR(&e->ip_info.ip));
        wifi_connected = true;
    }
}

void app_main(void)
{
    ring.mutex = xSemaphoreCreateMutex();
    ring.data_sem = xSemaphoreCreateBinary();
    client_mutex = xSemaphoreCreateMutex();
    ring.cap = (size_t)CONFIG_UART_OTA_BUFFER_KB * 1024;
    ring.buf = heap_caps_malloc(ring.cap, MALLOC_CAP_SPIRAM);
    if (!ring.buf) {
        ESP_LOGW(TAG, "PSRAM allocation failed, falling back to internal RAM");
        ring.buf = heap_caps_malloc(ring.cap, MALLOC_CAP_DEFAULT);
    }
    if (!ring.buf) {
        ESP_LOGE(TAG, "ring buffer allocation failed");
        return;
    }
    ESP_LOGI(TAG, "backlog ring buffer: %zu bytes", ring.cap);

    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                              wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                              wifi_event_handler, NULL));

    uart_config_t uart_cfg = {
        .baud_rate = CONFIG_UART_OTA_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(UART_PORT, 1024, 1024, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_PORT, &uart_cfg));
    ESP_ERROR_CHECK(uart_set_pin(UART_PORT, CONFIG_UART_OTA_TX_GPIO,
                                 CONFIG_UART_OTA_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));
    esp_netif_inherent_config_t sta_cfg =
        ESP_NETIF_INHERENT_DEFAULT_WIFI_STA();
    esp_netif_create_wifi(WIFI_IF_STA, &sta_cfg);
    wifi_config_t cfg = {
        .sta = {
            .ssid = CONFIG_UART_OTA_WIFI_SSID,
            .password = CONFIG_UART_OTA_WIFI_PASSWORD,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_connect());

    int waited = 0;
    while (!wifi_connected && waited < 20000) {
        vTaskDelay(pdMS_TO_TICKS(200));
        waited += 200;
    }
    if (!wifi_connected) {
        ESP_LOGW(TAG, "WiFi not up yet; tasks start anyway");
    }
    xTaskCreate(uart_rx_task, "uart_rx", 4096, NULL, 5, NULL);
    xTaskCreate(sender_task, "sender", 4096, NULL, 5, NULL);
    xTaskCreate(tcp_server_task, "tcp_server", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "uart-ota ready");
}
