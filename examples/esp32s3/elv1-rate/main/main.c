#include <stdbool.h>
#include <stdint.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "rate_limiter.h"
#include "sdkconfig.h"

static const char *TAG = "elv1_rate";

static rate_limiter_t limiter;
static SemaphoreHandle_t limiter_mutex;

static bool run_self_test(void)
{
    rate_limiter_t local;
    uint32_t window_us = (uint32_t)CONFIG_RATE_WINDOW_S * 1000000u;
    rate_limiter_init(&local, window_us, CONFIG_RATE_MAX_PER_WINDOW, CONFIG_RATE_HISTORY);

    bool burst_ok = true;
    for (uint32_t i = 0; i < (uint32_t)CONFIG_RATE_MAX_PER_WINDOW + 2; i++) {
        bool accepted = rate_limiter_record(&local, 0);
        if (accepted != (i < (uint32_t)CONFIG_RATE_MAX_PER_WINDOW)) {
            burst_ok = false;
        }
    }
    rate_limiter_snapshot_t snapshot;
    rate_limiter_snapshot(&local, 0, &snapshot);
    bool snapshot_ok = snapshot.in_window == (uint32_t)CONFIG_RATE_MAX_PER_WINDOW &&
                       snapshot.accepted == (uint32_t)CONFIG_RATE_MAX_PER_WINDOW &&
                       snapshot.dropped == 2 &&
                       snapshot.total_seen == (uint32_t)CONFIG_RATE_MAX_PER_WINDOW + 2 &&
                       snapshot.rate_per_s == (double)CONFIG_RATE_MAX_PER_WINDOW * 1e6 /
                                                  (double)window_us;

    int64_t later = (int64_t)window_us + 1;
    bool reaccepted = rate_limiter_record(&local, later);
    rate_limiter_snapshot(&local, later, &snapshot);
    bool reaccept_ok = reaccepted && snapshot.in_window == 1 &&
                       snapshot.rate_per_s == 1e6 / (double)window_us;

    bool pass = burst_ok && snapshot_ok && reaccept_ok;
    ESP_LOGI(TAG, "self-test %s", pass ? "PASS" : "FAIL");
    return pass;
}

static void uart_task(void *arg)
{
    (void)arg;
    uint8_t buf[128];
    uint32_t run = 0;
    for (;;) {
        int n = uart_read_bytes(UART_NUM_1, buf, sizeof(buf), pdMS_TO_TICKS(100));
        if (n <= 0) {
            continue;
        }
        for (int i = 0; i < n; i++) {
            if (buf[i] == 0x1B) {
                run++;
                continue;
            }
            if (run >= 4 && buf[i] == 0x01) {
                if (xSemaphoreTake(limiter_mutex, portMAX_DELAY) == pdTRUE) {
                    (void)rate_limiter_record(&limiter, esp_timer_get_time());
                    xSemaphoreGive(limiter_mutex);
                }
            }
            run = 0;
        }
    }
}

static void report_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_RATE_REPORT_INTERVAL_S * 1000));
        rate_limiter_snapshot_t snapshot = {0};
        if (xSemaphoreTake(limiter_mutex, portMAX_DELAY) == pdTRUE) {
            rate_limiter_snapshot(&limiter, esp_timer_get_time(), &snapshot);
            xSemaphoreGive(limiter_mutex);
        }
        ESP_LOGI(TAG,
                 "rate window_s=%u in_window=%u rate_per_s=%.3f accepted=%u dropped=%u total=%u",
                 (unsigned)CONFIG_RATE_WINDOW_S, (unsigned)snapshot.in_window, snapshot.rate_per_s,
                 (unsigned)snapshot.accepted, (unsigned)snapshot.dropped,
                 (unsigned)snapshot.total_seen);
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_RATE_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_RATE_UART_TX_GPIO, CONFIG_RATE_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    limiter_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(limiter_mutex != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    rate_limiter_init(&limiter, (uint32_t)CONFIG_RATE_WINDOW_S * 1000000u,
                      CONFIG_RATE_MAX_PER_WINDOW, CONFIG_RATE_HISTORY);
    ESP_LOGI(TAG, "ELV1 rate ready: TX GPIO %d, RX GPIO %d, %d baud, window %d s, max %d per window, history %d",
             CONFIG_RATE_UART_TX_GPIO, CONFIG_RATE_UART_RX_GPIO, CONFIG_RATE_UART_BAUD,
             (int)CONFIG_RATE_WINDOW_S, (int)CONFIG_RATE_MAX_PER_WINDOW, (int)CONFIG_RATE_HISTORY);
    (void)run_self_test();
    xTaskCreate(uart_task, "uart_task", 4096, NULL, 5, NULL);
    xTaskCreate(report_task, "report_task", 4096, NULL, 5, NULL);
}
