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
#include "stats.h"

static const char *TAG = "elv1_stats";

#define MARKER_BYTE 0x1Bu
#define MARKER_RUN 4u
#define START_BYTE 0x01u
#define END_BYTE 0x1Au

static estats_t stats;
static SemaphoreHandle_t stats_mutex;

static void format_obis(char *buf, size_t len, const uint8_t obis[6])
{
    (void)snprintf(buf, len, "%u-%u:%u.%u.%u*%u", (unsigned)obis[0], (unsigned)obis[1],
                   (unsigned)obis[2], (unsigned)obis[3], (unsigned)obis[4], (unsigned)obis[5]);
}

static bool run_self_test(void)
{
    estats_t local;
    estats_init(&local, 2);

    static const uint8_t energy[] = {0x02, 0x06, 0x01, 0x00, 0x01, 0x08, 0x00, 0xFF, 0x42,
                                     0x00, 0x63, 0x03, 0x41, 0x00, 0x41, 0x01, 0x42, 0x00, 0x64};
    static const uint8_t power[] = {0x02, 0x06, 0x01, 0x00, 0x10, 0x07, 0x00, 0xFF, 0x41, 0xC8};
    static const uint8_t plain[] = {0x42, 0x00, 0x2A};

    bool telegrams_ok = estats_telegram(&local, 100, energy, sizeof(energy)) &&
                        estats_telegram(&local, 200, power, sizeof(power)) &&
                        estats_telegram(&local, 300, energy, sizeof(energy));

    estats_snapshot_t snapshot;
    estats_snapshot(&local, &snapshot);
    bool totals_ok = snapshot.window_telegrams == 3 && snapshot.total_telegrams == 3 &&
                     snapshot.window_obis == 3 && snapshot.total_obis == 3 &&
                     snapshot.window_bytes == (uint32_t)(2 * sizeof(energy) + sizeof(power)) &&
                     snapshot.used == 2 && snapshot.window_overflow == 0;

    bool energy_ok = snapshot.entries[0].count == 2 && snapshot.entries[0].sum == 200 &&
                     snapshot.entries[0].min == 100 && snapshot.entries[0].max == 100 &&
                     snapshot.entries[0].has_value && snapshot.entries[0].obis[3] == 8;
    bool power_ok = snapshot.entries[1].count == 1 && snapshot.entries[1].sum == -56 &&
                    snapshot.entries[1].min == -56 && snapshot.entries[1].max == -56 &&
                    snapshot.entries[1].obis[3] == 7;

    bool negative_ok = !estats_telegram(&local, -1, plain, sizeof(plain));
    estats_snapshot(&local, &snapshot);
    negative_ok = negative_ok && snapshot.window_rejected == 1 && snapshot.total_rejected == 1 &&
                  snapshot.window_telegrams == 3;

    bool overflow_ok = !estats_observe(&local, (const uint8_t[]){1, 0, 1, 1, 0, 0xFF}, 7);
    estats_snapshot(&local, &snapshot);
    overflow_ok = overflow_ok && snapshot.window_overflow == 1 && snapshot.used == 2;

    estats_reset_window(&local);
    estats_snapshot(&local, &snapshot);
    bool reset_ok = snapshot.window_telegrams == 0 && snapshot.window_obis == 0 &&
                    snapshot.used == 0 && snapshot.total_telegrams == 3 &&
                    snapshot.total_obis == 3;

    estats_t inert;
    estats_init(&inert, 0);
    bool inert_ok = !estats_telegram(&inert, 100, plain, sizeof(plain));
    estats_snapshot(&inert, &snapshot);
    inert_ok = inert_ok && snapshot.total_telegrams == 0 && snapshot.total_rejected == 1;

    estats_pair_t pair;
    bool scan_ok = estats_scan_values(energy, sizeof(energy), &pair, 1) == 1 &&
                   pair.value == 100 && pair.obis[2] == 1 && pair.obis[3] == 8 &&
                   estats_scan_values(power, sizeof(power), &pair, 1) == 1 && pair.value == -56 &&
                   estats_scan_values(plain, sizeof(plain), &pair, 1) == 0;

    bool pass = telegrams_ok && totals_ok && energy_ok && power_ok && negative_ok && overflow_ok &&
                reset_ok && inert_ok && scan_ok;
    ESP_LOGI(TAG, "self-test %s", pass ? "PASS" : "FAIL");
    return pass;
}

static void uart_task(void *arg)
{
    (void)arg;
    uint8_t buf[128];
    uint8_t frame[CONFIG_STATS_MAX_FRAME_LEN];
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
                if (xSemaphoreTake(stats_mutex, portMAX_DELAY) == pdTRUE) {
                    (void)estats_telegram(&stats, esp_timer_get_time(), frame, frame_len);
                    xSemaphoreGive(stats_mutex);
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
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_STATS_REPORT_INTERVAL_S * 1000));
        estats_snapshot_t snapshot = {0};
        if (xSemaphoreTake(stats_mutex, portMAX_DELAY) == pdTRUE) {
            estats_snapshot(&stats, &snapshot);
            estats_reset_window(&stats);
            xSemaphoreGive(stats_mutex);
        }
        ESP_LOGI(TAG,
                 "stats-report window_telegrams=%u window_bytes=%u window_obis=%u "
                 "window_rejected=%u window_overflow=%u total_telegrams=%u total_bytes=%u "
                 "total_obis=%u total_rejected=%u total_overflow=%u",
                 (unsigned)snapshot.window_telegrams, (unsigned)snapshot.window_bytes,
                 (unsigned)snapshot.window_obis, (unsigned)snapshot.window_rejected,
                 (unsigned)snapshot.window_overflow, (unsigned)snapshot.total_telegrams,
                 (unsigned)snapshot.total_bytes, (unsigned)snapshot.total_obis,
                 (unsigned)snapshot.total_rejected, (unsigned)snapshot.total_overflow);
        for (uint32_t i = 0; i < snapshot.used; i++) {
            char obis_text[32];
            format_obis(obis_text, sizeof(obis_text), snapshot.entries[i].obis);
            ESP_LOGI(TAG, "stats obis=%s count=%u sum=%lld min=%lld max=%lld", obis_text,
                     (unsigned)snapshot.entries[i].count, (long long)snapshot.entries[i].sum,
                     (long long)snapshot.entries[i].min, (long long)snapshot.entries[i].max);
        }
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_STATS_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_STATS_UART_TX_GPIO, CONFIG_STATS_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    stats_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(stats_mutex != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    estats_init(&stats, CONFIG_STATS_OBIS_CAPACITY);
    ESP_LOGI(TAG,
             "ELV1 stats ready: TX GPIO %d, RX GPIO %d, %d baud, obis capacity %d, max frame "
             "%d bytes, report interval %d s",
             CONFIG_STATS_UART_TX_GPIO, CONFIG_STATS_UART_RX_GPIO, CONFIG_STATS_UART_BAUD,
             (int)CONFIG_STATS_OBIS_CAPACITY, (int)CONFIG_STATS_MAX_FRAME_LEN,
             (int)CONFIG_STATS_REPORT_INTERVAL_S);
    (void)run_self_test();
    xTaskCreate(uart_task, "uart_task", 4096, NULL, 5, NULL);
    xTaskCreate(report_task, "report_task", 4096, NULL, 5, NULL);
}
