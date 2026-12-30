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
#include "peak.h"

static const char *TAG = "elv1_peak";

#define MARKER_BYTE 0x1Bu
#define MARKER_RUN 4u
#define START_BYTE 0x01u
#define END_BYTE 0x1Au

static epk_t peak;
static SemaphoreHandle_t peak_mutex;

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
    static const uint8_t blank_obis[6] = {0, 0, 0, 0, 0, 0};
    static const uint8_t code_a[] = {1, 0, 1, 8, 0, 0xFF};
    static const uint8_t code_b[] = {1, 0, 16, 7, 0, 0xFF};
    static const uint8_t code_c[] = {1, 0, 1, 1, 0, 0xFF};

    epk_t local;
    epk_init(&local, 2);
    bool telegrams_ok = epk_telegram(&local, 1000, energy, sizeof(energy)) &&
                        epk_telegram(&local, 2000, power, sizeof(power)) &&
                        epk_telegram(&local, 3000, energy, sizeof(energy));
    epk_snapshot_t snapshot;
    epk_snapshot(&local, &snapshot);
    bool totals_ok = snapshot.capacity == 2 && snapshot.used == 2 &&
                     snapshot.total_telegrams == 3 &&
                     snapshot.total_bytes == (uint32_t)(2 * sizeof(energy) + sizeof(power)) &&
                     snapshot.total_samples == 3 && snapshot.rejected == 0 &&
                     snapshot.bad_obis == 0 && snapshot.overflow == 0;
    bool energy_ok = snapshot.entries[0].peak_value == 100 &&
                     snapshot.entries[0].peak_timestamp_us == 1000 &&
                     snapshot.entries[0].samples == 2 && snapshot.entries[0].peak_hits == 2 &&
                     snapshot.entries[0].obis[3] == 8;
    bool power_ok = snapshot.entries[1].peak_value == -56 &&
                    snapshot.entries[1].peak_timestamp_us == 2000 &&
                    snapshot.entries[1].samples == 1 && snapshot.entries[1].peak_hits == 1 &&
                    snapshot.entries[1].obis[3] == 7;

    bool negative_ok = !epk_telegram(&local, -1, plain, sizeof(plain));
    epk_snapshot(&local, &snapshot);
    negative_ok = negative_ok && snapshot.rejected == 1 && snapshot.total_telegrams == 3;

    bool bad_obis_ok = !epk_observe(&local, 4000, blank_obis, 5);
    epk_snapshot(&local, &snapshot);
    bad_obis_ok = bad_obis_ok && snapshot.bad_obis == 1 && snapshot.used == 2;

    epk_t direct;
    epk_init(&direct, 2);
    bool direct_ok = epk_observe(&direct, 10, code_a, 10) && epk_observe(&direct, 20, code_a, 20) &&
                     epk_observe(&direct, 30, code_a, 30) && epk_observe(&direct, 40, code_a, 20) &&
                     epk_observe(&direct, 50, code_b, -100) && epk_observe(&direct, 60, code_b, -56);
    epk_snapshot(&direct, &snapshot);
    direct_ok = direct_ok && snapshot.entries[0].peak_value == 30 &&
                snapshot.entries[0].peak_timestamp_us == 30 && snapshot.entries[0].samples == 4 &&
                snapshot.entries[0].peak_hits == 1 && snapshot.entries[1].peak_value == -56 &&
                snapshot.entries[1].peak_timestamp_us == 60 && snapshot.entries[1].samples == 2 &&
                snapshot.entries[1].peak_hits == 1;
    bool overflow_ok = !epk_observe(&direct, 70, code_c, 7);
    epk_snapshot(&direct, &snapshot);
    overflow_ok = overflow_ok && snapshot.overflow == 1 && snapshot.used == 2;

    epk_t no_capacity;
    epk_init(&no_capacity, 0);
    bool inert_ok = !epk_telegram(&no_capacity, 100, plain, sizeof(plain));
    epk_snapshot(&no_capacity, &snapshot);
    inert_ok = inert_ok && snapshot.rejected == 1 && snapshot.total_telegrams == 0;

    epk_pair_t pair;
    bool scan_ok = epk_scan_values(energy, sizeof(energy), &pair, 1) == 1 && pair.value == 100 &&
                   pair.obis[2] == 1 && pair.obis[3] == 8 &&
                   epk_scan_values(power, sizeof(power), &pair, 1) == 1 && pair.value == -56 &&
                   epk_scan_values(plain, sizeof(plain), &pair, 1) == 0;

    bool pass = telegrams_ok && totals_ok && energy_ok && power_ok && negative_ok && bad_obis_ok &&
                direct_ok && overflow_ok && inert_ok && scan_ok;
    ESP_LOGI(TAG, "self-test %s", pass ? "PASS" : "FAIL");
    return pass;
}

static void uart_task(void *arg)
{
    (void)arg;
    uint8_t buf[128];
    uint8_t frame[CONFIG_PEAK_MAX_FRAME_LEN];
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
                if (xSemaphoreTake(peak_mutex, portMAX_DELAY) == pdTRUE) {
                    (void)epk_telegram(&peak, esp_timer_get_time(), frame, frame_len);
                    xSemaphoreGive(peak_mutex);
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
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_PEAK_REPORT_INTERVAL_S * 1000));
        epk_snapshot_t snapshot = {0};
        if (xSemaphoreTake(peak_mutex, portMAX_DELAY) == pdTRUE) {
            epk_snapshot(&peak, &snapshot);
            xSemaphoreGive(peak_mutex);
        }
        ESP_LOGI(TAG,
                 "peak-report capacity=%u entries=%u total_telegrams=%u total_bytes=%u "
                 "total_samples=%u rejected=%u bad_obis=%u overflow=%u",
                 (unsigned)snapshot.capacity, (unsigned)snapshot.used,
                 (unsigned)snapshot.total_telegrams, (unsigned)snapshot.total_bytes,
                 (unsigned)snapshot.total_samples, (unsigned)snapshot.rejected,
                 (unsigned)snapshot.bad_obis, (unsigned)snapshot.overflow);
        for (uint32_t i = 0; i < snapshot.used; i++) {
            char obis_text[32];
            format_obis(obis_text, sizeof(obis_text), snapshot.entries[i].obis);
            ESP_LOGI(TAG,
                     "peak obis=%s peak=%lld peak_timestamp_us=%lld samples=%u peak_hits=%u",
                     obis_text, (long long)snapshot.entries[i].peak_value,
                     (long long)snapshot.entries[i].peak_timestamp_us,
                     (unsigned)snapshot.entries[i].samples,
                     (unsigned)snapshot.entries[i].peak_hits);
        }
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_PEAK_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_PEAK_UART_TX_GPIO, CONFIG_PEAK_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    peak_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(peak_mutex != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    epk_init(&peak, CONFIG_PEAK_OBIS_CAPACITY);
    ESP_LOGI(TAG,
             "ELV1 peak ready: TX GPIO %d, RX GPIO %d, %d baud, obis capacity %d, max frame %d "
             "bytes, report interval %d s",
             CONFIG_PEAK_UART_TX_GPIO, CONFIG_PEAK_UART_RX_GPIO, CONFIG_PEAK_UART_BAUD,
             (int)CONFIG_PEAK_OBIS_CAPACITY, (int)CONFIG_PEAK_MAX_FRAME_LEN,
             (int)CONFIG_PEAK_REPORT_INTERVAL_S);
    (void)run_self_test();
    xTaskCreate(uart_task, "uart_task", 4096, NULL, 5, NULL);
    xTaskCreate(report_task, "report_task", 4096, NULL, 5, NULL);
}
