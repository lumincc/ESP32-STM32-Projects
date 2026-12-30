#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "avg.h"

static const char *TAG = "elv1_avg";

#define MARKER_BYTE 0x1Bu
#define MARKER_RUN 4u
#define START_BYTE 0x01u
#define END_BYTE 0x1Au

static eavg_t avg;
static SemaphoreHandle_t avg_mutex;

static void format_obis(char *buf, size_t len, const uint8_t obis[6])
{
    (void)snprintf(buf, len, "%u-%u:%u.%u.%u*%u", (unsigned)obis[0], (unsigned)obis[1],
                   (unsigned)obis[2], (unsigned)obis[3], (unsigned)obis[4], (unsigned)obis[5]);
}

static bool run_self_test(void)
{
    static const uint8_t energy[] = {0x02, 0x06, 0x01, 0x00, 0x01, 0x08, 0x00, 0xFF, 0x42,
                                     0x00, 0x63, 0x03, 0x41, 0x00, 0x41, 0x01, 0x42, 0x00, 0x64};
    static const uint8_t power[] = {0x02, 0x06, 0x01, 0x00, 0x10, 0x07, 0x00, 0xFF, 0x41, 0xC8};
    static const uint8_t plain[] = {0x42, 0x00, 0x2A};

    eavg_t local;
    eavg_init(&local, 2, 3);
    bool telegrams_ok = eavg_telegram(&local, 100, energy, sizeof(energy)) &&
                        eavg_telegram(&local, 200, power, sizeof(power)) &&
                        eavg_telegram(&local, 300, energy, sizeof(energy));
    eavg_snapshot_t snapshot;
    eavg_snapshot(&local, &snapshot);
    bool totals_ok = snapshot.window == 3 && snapshot.used == 2 && snapshot.total_telegrams == 3 &&
                     snapshot.total_samples == 3 &&
                     snapshot.total_bytes == (uint32_t)(2 * sizeof(energy) + sizeof(power)) &&
                     snapshot.rejected == 0 && snapshot.overflow == 0;
    bool energy_ok = snapshot.entries[0].count == 2 && snapshot.entries[0].total == 2 &&
                     snapshot.entries[0].sum == 200 && snapshot.entries[0].mean == 100 &&
                     snapshot.entries[0].mean_milli == 100000 && !snapshot.entries[0].full &&
                     snapshot.entries[0].obis[3] == 8;
    bool power_ok = snapshot.entries[1].count == 1 && snapshot.entries[1].sum == -56 &&
                    snapshot.entries[1].mean == -56 && snapshot.entries[1].mean_milli == -56000 &&
                    snapshot.entries[1].obis[3] == 7;

    bool negative_ok = !eavg_telegram(&local, -1, plain, sizeof(plain));
    eavg_snapshot(&local, &snapshot);
    negative_ok = negative_ok && snapshot.rejected == 1 && snapshot.total_telegrams == 3;

    eavg_t sliding;
    eavg_init(&sliding, 2, 3);
    static const uint8_t code_a[] = {1, 0, 1, 8, 0, 0xFF};
    static const uint8_t code_b[] = {1, 0, 16, 7, 0, 0xFF};
    static const uint8_t code_c[] = {1, 0, 1, 1, 0, 0xFF};
    bool sliding_ok = eavg_observe(&sliding, code_a, 10) && eavg_observe(&sliding, code_a, 20) &&
                      eavg_observe(&sliding, code_a, 30) && eavg_observe(&sliding, code_a, 40) &&
                      eavg_observe(&sliding, code_b, -56);
    eavg_snapshot(&sliding, &snapshot);
    sliding_ok = sliding_ok && snapshot.entries[0].count == 3 && snapshot.entries[0].total == 4 &&
                 snapshot.entries[0].sum == 90 && snapshot.entries[0].mean == 30 &&
                 snapshot.entries[0].mean_milli == 30000 && snapshot.entries[0].full &&
                 snapshot.entries[1].count == 1 && snapshot.entries[1].mean == -56;
    bool overflow_ok = !eavg_observe(&sliding, code_c, 7);
    eavg_snapshot(&sliding, &snapshot);
    overflow_ok = overflow_ok && snapshot.overflow == 1 && snapshot.used == 2;

    eavg_t fractional;
    eavg_init(&fractional, 1, 3);
    bool fractional_ok = eavg_observe(&fractional, code_a, 1) &&
                         eavg_observe(&fractional, code_a, 2) &&
                         eavg_observe(&fractional, code_a, 2);
    eavg_snapshot(&fractional, &snapshot);
    fractional_ok = fractional_ok && snapshot.entries[0].sum == 5 &&
                    snapshot.entries[0].mean == 1 && snapshot.entries[0].mean_milli == 1666;

    eavg_t no_window;
    eavg_init(&no_window, 2, 0);
    bool window_zero_ok = !eavg_telegram(&no_window, 100, plain, sizeof(plain));
    eavg_snapshot(&no_window, &snapshot);
    window_zero_ok = window_zero_ok && snapshot.rejected == 1 && snapshot.total_telegrams == 0;

    eavg_t no_capacity;
    eavg_init(&no_capacity, 0, 3);
    bool inert_ok = !eavg_telegram(&no_capacity, 100, plain, sizeof(plain));

    eavg_pair_t pair;
    bool scan_ok = eavg_scan_values(energy, sizeof(energy), &pair, 1) == 1 && pair.value == 100 &&
                   pair.obis[2] == 1 && pair.obis[3] == 8 &&
                   eavg_scan_values(power, sizeof(power), &pair, 1) == 1 && pair.value == -56 &&
                   eavg_scan_values(plain, sizeof(plain), &pair, 1) == 0;

    bool pass = telegrams_ok && totals_ok && energy_ok && power_ok && negative_ok && sliding_ok &&
                overflow_ok && fractional_ok && window_zero_ok && inert_ok && scan_ok;
    ESP_LOGI(TAG, "self-test %s", pass ? "PASS" : "FAIL");
    return pass;
}

static void uart_task(void *arg)
{
    (void)arg;
    uint8_t buf[128];
    uint8_t frame[CONFIG_AVG_MAX_FRAME_LEN];
    size_t frame_len = 0;
    bool in_frame = false;
    uint32_t run = 0;
    for (;;) {
        int n = uart_read_bytes(UART_NUM_1, buf, sizeof(buf), pdMS_TO_TICKS(100));
        if (n <= 0) {
            continue;
        }
        for (int i = 0; i < n; i++) {
            uint8_t byte = buf[i];
            if (byte == MARKER_BYTE) {
                run++;
                continue;
            }
            if (run >= MARKER_RUN && byte == START_BYTE) {
                in_frame = true;
                frame_len = 0;
                run = 0;
                continue;
            }
            if (run >= MARKER_RUN && byte == END_BYTE && in_frame) {
                if (xSemaphoreTake(avg_mutex, portMAX_DELAY) == pdTRUE) {
                    (void)eavg_telegram(&avg, esp_timer_get_time(), frame, frame_len);
                    xSemaphoreGive(avg_mutex);
                }
                in_frame = false;
                frame_len = 0;
                run = 0;
                continue;
            }
            if (in_frame) {
                for (uint32_t k = 0; k < run; k++) {
                    if (frame_len < sizeof(frame)) {
                        frame[frame_len++] = MARKER_BYTE;
                    } else {
                        in_frame = false;
                        frame_len = 0;
                        break;
                    }
                }
                if (in_frame) {
                    if (frame_len < sizeof(frame)) {
                        frame[frame_len++] = byte;
                    } else {
                        in_frame = false;
                        frame_len = 0;
                    }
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
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_AVG_REPORT_INTERVAL_S * 1000));
        eavg_snapshot_t snapshot = {0};
        if (xSemaphoreTake(avg_mutex, portMAX_DELAY) == pdTRUE) {
            eavg_snapshot(&avg, &snapshot);
            xSemaphoreGive(avg_mutex);
        }
        ESP_LOGI(TAG,
                 "avg-report window=%u capacity=%u entries=%u total_telegrams=%u "
                 "total_bytes=%u total_samples=%u rejected=%u overflow=%u",
                 (unsigned)snapshot.window, (unsigned)snapshot.capacity,
                 (unsigned)snapshot.used, (unsigned)snapshot.total_telegrams,
                 (unsigned)snapshot.total_bytes, (unsigned)snapshot.total_samples,
                 (unsigned)snapshot.rejected, (unsigned)snapshot.overflow);
        for (uint32_t i = 0; i < snapshot.used; i++) {
            char obis_text[32];
            format_obis(obis_text, sizeof(obis_text), snapshot.entries[i].obis);
            ESP_LOGI(TAG,
                     "avg obis=%s window=%u count=%u total=%u sum=%lld mean=%lld "
                     "mean_milli=%lld full=%d",
                     obis_text, (unsigned)snapshot.window, (unsigned)snapshot.entries[i].count,
                     (unsigned)snapshot.entries[i].total, (long long)snapshot.entries[i].sum,
                     (long long)snapshot.entries[i].mean,
                     (long long)snapshot.entries[i].mean_milli, snapshot.entries[i].full ? 1 : 0);
        }
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_AVG_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_AVG_UART_TX_GPIO, CONFIG_AVG_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    avg_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(avg_mutex != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    eavg_init(&avg, CONFIG_AVG_OBIS_CAPACITY, CONFIG_AVG_WINDOW);
    ESP_LOGI(TAG,
             "ELV1 avg ready: TX GPIO %d, RX GPIO %d, %d baud, obis capacity %d, window %d, "
             "max frame %d bytes, report interval %d s",
             CONFIG_AVG_UART_TX_GPIO, CONFIG_AVG_UART_RX_GPIO, CONFIG_AVG_UART_BAUD,
             (int)CONFIG_AVG_OBIS_CAPACITY, (int)CONFIG_AVG_WINDOW,
             (int)CONFIG_AVG_MAX_FRAME_LEN, (int)CONFIG_AVG_REPORT_INTERVAL_S);
    (void)run_self_test();
    xTaskCreate(uart_task, "uart_task", 4096, NULL, 5, NULL);
    xTaskCreate(report_task, "report_task", 4096, NULL, 5, NULL);
}
