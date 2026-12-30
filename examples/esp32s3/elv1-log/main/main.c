#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "elog.h"
#include "sdkconfig.h"

static const char *TAG = "elv1_log";

#define MARKER_BYTE 0x1Bu
#define MARKER_RUN 4u
#define START_BYTE 0x01u
#define END_BYTE 0x1Au

static elog_t logger;
static SemaphoreHandle_t logger_mutex;

static void format_obis(char *buf, size_t len, const uint8_t obis[6])
{
    (void)snprintf(buf, len, "%u-%u:%u.%u.%u*%u", (unsigned)obis[0], (unsigned)obis[1],
                   (unsigned)obis[2], (unsigned)obis[3], (unsigned)obis[4], (unsigned)obis[5]);
}

static bool run_self_test(void)
{
    elog_t local;
    elog_init(&local, 2);

    static const uint8_t with_obis[] = {0x02, 0x06, 0x01, 0x00, 0x01, 0x08, 0x00, 0xFF,
                                        0x02, 0x06, 0x01, 0x00, 0x01, 0x07, 0x00, 0xFF};
    static const uint8_t plain[] = {0x42, 0x00, 0x2A};

    bool appends_ok = elog_append(&local, 100, with_obis, sizeof(with_obis)) &&
                      elog_append(&local, 200, plain, sizeof(plain)) &&
                      elog_append(&local, 300, with_obis, sizeof(with_obis));

    elog_entry_t latest;
    bool latest_ok = elog_get_latest(&local, 0, &latest) && latest.seq == 3 &&
                     latest.timestamp_us == 300 && latest.byte_len == (uint32_t)sizeof(with_obis) &&
                     latest.has_obis && latest.obis_count == 2 && latest.obis[2] == 1 &&
                     latest.obis[3] == 8;
    elog_entry_t previous;
    bool previous_ok = elog_get_latest(&local, 1, &previous) && previous.seq == 2 &&
                       previous.timestamp_us == 200 && !previous.has_obis && previous.obis_count == 0;
    bool beyond_ok = !elog_get_latest(&local, 2, &latest);

    elog_snapshot_t snapshot;
    elog_snapshot(&local, &snapshot);
    bool snapshot_ok = snapshot.total == 3 && snapshot.stored == 2 && snapshot.overwritten == 1 &&
                       snapshot.rejected == 0 && snapshot.obis_seen == 4 && snapshot.has_last &&
                       snapshot.last_seq == 3 && snapshot.last_timestamp_us == 300;

    bool negative_ok = !elog_append(&local, -1, plain, sizeof(plain));
    elog_snapshot(&local, &snapshot);
    negative_ok = negative_ok && snapshot.rejected == 1 && snapshot.total == 3;

    elog_t inert;
    elog_init(&inert, 0);
    bool inert_ok = !elog_append(&inert, 100, plain, sizeof(plain));
    elog_snapshot(&inert, &snapshot);
    inert_ok = inert_ok && snapshot.rejected == 1 && snapshot.total == 0 && !snapshot.has_last;

    bool scan_ok = elog_scan_obis(with_obis, sizeof(with_obis), NULL) == 2 &&
                   elog_scan_obis(plain, sizeof(plain), NULL) == 0;

    bool pass = appends_ok && latest_ok && previous_ok && beyond_ok && snapshot_ok && negative_ok &&
                inert_ok && scan_ok;
    ESP_LOGI(TAG, "self-test %s", pass ? "PASS" : "FAIL");
    return pass;
}

static void uart_task(void *arg)
{
    (void)arg;
    uint8_t buf[128];
    uint8_t frame[CONFIG_LOG_MAX_FRAME_LEN];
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
                if (xSemaphoreTake(logger_mutex, portMAX_DELAY) == pdTRUE) {
                    (void)elog_append(&logger, esp_timer_get_time(), frame, frame_len);
                    xSemaphoreGive(logger_mutex);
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
    elog_entry_t latest[CONFIG_LOG_REPORT_LATEST];
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_LOG_REPORT_INTERVAL_S * 1000));
        elog_snapshot_t snapshot = {0};
        uint32_t latest_count = 0;
        if (xSemaphoreTake(logger_mutex, portMAX_DELAY) == pdTRUE) {
            elog_snapshot(&logger, &snapshot);
            while (latest_count < (uint32_t)CONFIG_LOG_REPORT_LATEST &&
                   elog_get_latest(&logger, latest_count, &latest[latest_count])) {
                latest_count++;
            }
            xSemaphoreGive(logger_mutex);
        }
        ESP_LOGI(TAG,
                 "log-report total=%u stored=%u overwritten=%u rejected=%u obis=%u last_seq=%u "
                 "last_ts_us=%lld",
                 (unsigned)snapshot.total, (unsigned)snapshot.stored,
                 (unsigned)snapshot.overwritten, (unsigned)snapshot.rejected,
                 (unsigned)snapshot.obis_seen, (unsigned)snapshot.last_seq,
                 (long long)snapshot.last_timestamp_us);
        for (uint32_t i = 0; i < latest_count; i++) {
            char obis_text[32];
            if (latest[i].has_obis) {
                format_obis(obis_text, sizeof(obis_text), latest[i].obis);
                ESP_LOGI(TAG, "log seq=%u ts_us=%lld len=%u obis=%s obis_count=%u",
                         (unsigned)latest[i].seq, (long long)latest[i].timestamp_us,
                         (unsigned)latest[i].byte_len, obis_text, (unsigned)latest[i].obis_count);
            } else {
                ESP_LOGI(TAG, "log seq=%u ts_us=%lld len=%u obis=none obis_count=0",
                         (unsigned)latest[i].seq, (long long)latest[i].timestamp_us,
                         (unsigned)latest[i].byte_len);
            }
        }
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_LOG_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_LOG_UART_TX_GPIO, CONFIG_LOG_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    logger_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(logger_mutex != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    elog_init(&logger, CONFIG_LOG_CAPACITY);
    ESP_LOGI(TAG, "ELV1 log ready: TX GPIO %d, RX GPIO %d, %d baud, capacity %d, max frame %d bytes",
             CONFIG_LOG_UART_TX_GPIO, CONFIG_LOG_UART_RX_GPIO, CONFIG_LOG_UART_BAUD,
             (int)CONFIG_LOG_CAPACITY, (int)CONFIG_LOG_MAX_FRAME_LEN);
    (void)run_self_test();
    xTaskCreate(uart_task, "uart_task", 4096, NULL, 5, NULL);
    xTaskCreate(report_task, "report_task", 4096, NULL, 5, NULL);
}
