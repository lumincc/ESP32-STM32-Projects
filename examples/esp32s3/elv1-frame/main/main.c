#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "frame_detect.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "elv1_frame";

static frame_detect_t detector;

static void on_frame(void *user, const frame_detect_result_t *result)
{
    (void)user;
    ESP_LOGI(TAG, "frame len=%u %s", (unsigned)result->length, result->ok ? "OK" : "FAIL");
}

typedef struct {
    int calls;
    bool last_ok;
    uint32_t last_len;
} capture_t;

static void capture_frame(void *user, const frame_detect_result_t *result)
{
    capture_t *capture = (capture_t *)user;
    capture->calls++;
    capture->last_ok = result->ok;
    capture->last_len = result->length;
}

static void feed_bytes(frame_detect_t *target, const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        frame_detect_feed(target, data[i]);
    }
}

static void feed_start(frame_detect_t *target)
{
    static const uint8_t marker[] = {0x1B, 0x1B, 0x1B, 0x1B, 0x01};
    feed_bytes(target, marker, sizeof(marker));
}

static void feed_end(frame_detect_t *target)
{
    static const uint8_t marker[] = {0x1B, 0x1B, 0x1B, 0x1B, 0x1A};
    feed_bytes(target, marker, sizeof(marker));
}

static bool run_self_test(void)
{
    frame_detect_t local;
    capture_t capture = {0};
    frame_detect_init(&local, 1024, capture_frame, &capture);

    static const uint8_t garbage[] = {0x00, 0xFF};
    static const uint8_t payload[] = {0x42, 0x00, 0x2A};
    feed_bytes(&local, garbage, sizeof(garbage));
    feed_start(&local);
    feed_bytes(&local, payload, sizeof(payload));
    feed_end(&local);
    bool valid_ok = capture.calls == 1 && capture.last_ok && capture.last_len == 3 &&
                    frame_detect_stats(&local)->frames_ok == 1 &&
                    frame_detect_stats(&local)->garbage_bytes == 2;

    feed_start(&local);
    feed_end(&local);
    bool empty_ok = capture.calls == 2 && !capture.last_ok && capture.last_len == 0 &&
                    frame_detect_stats(&local)->empty_frames == 1;

    static const uint8_t first[] = {0x01};
    static const uint8_t second[] = {0x02};
    feed_start(&local);
    feed_bytes(&local, first, sizeof(first));
    feed_start(&local);
    feed_bytes(&local, second, sizeof(second));
    feed_end(&local);
    bool missing_end_ok = capture.calls == 3 && capture.last_ok && capture.last_len == 1 &&
                          frame_detect_stats(&local)->missing_end == 1;

    static const uint8_t embedded[] = {0x1B, 0x1B, 0x1B, 0x1B, 0x55, 0x42};
    feed_start(&local);
    feed_bytes(&local, embedded, sizeof(embedded));
    feed_end(&local);
    bool embedded_ok = capture.calls == 4 && capture.last_ok && capture.last_len == 6;

    frame_detect_t small;
    capture_t small_capture = {0};
    frame_detect_init(&small, 4, capture_frame, &small_capture);
    static const uint8_t too_long[] = {1, 2, 3, 4, 5};
    feed_start(&small);
    feed_bytes(&small, too_long, sizeof(too_long));
    feed_end(&small);
    bool overlong_ok = small_capture.calls == 0 && frame_detect_stats(&small)->overlong == 1;

    frame_detect_t stray;
    capture_t stray_capture = {0};
    frame_detect_init(&stray, 1024, capture_frame, &stray_capture);
    feed_end(&stray);
    feed_start(&stray);
    feed_bytes(&stray, payload, sizeof(payload));
    feed_end(&stray);
    bool stray_ok = stray_capture.calls == 1 && stray_capture.last_ok &&
                    frame_detect_stats(&stray)->garbage_bytes == 5;

    bool pass = valid_ok && empty_ok && missing_end_ok && embedded_ok && overlong_ok && stray_ok;
    ESP_LOGI(TAG, "self-test %s", pass ? "PASS" : "FAIL");
    return pass;
}

static void uart_task(void *arg)
{
    (void)arg;
    uint8_t buf[128];
    for (;;) {
        int n = uart_read_bytes(UART_NUM_1, buf, sizeof(buf), pdMS_TO_TICKS(100));
        if (n <= 0) {
            continue;
        }
        for (int i = 0; i < n; i++) {
            frame_detect_feed(&detector, buf[i]);
        }
    }
}

static void report_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_FRAME_REPORT_INTERVAL_S * 1000));
        const frame_detect_stats_t *stats = frame_detect_stats(&detector);
        ESP_LOGI(TAG,
                 "frames_ok=%u frames_bad=%u missing_end=%u empty_frames=%u overlong=%u "
                 "garbage_bytes=%u bytes_seen=%u last_report_us=%lld",
                 (unsigned)stats->frames_ok, (unsigned)stats->frames_bad,
                 (unsigned)stats->missing_end, (unsigned)stats->empty_frames,
                 (unsigned)stats->overlong, (unsigned)stats->garbage_bytes,
                 (unsigned)stats->bytes_seen, (long long)esp_timer_get_time());
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_FRAME_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_FRAME_UART_TX_GPIO, CONFIG_FRAME_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    frame_detect_init(&detector, CONFIG_FRAME_MAX_FRAME_LEN, on_frame, NULL);
    ESP_LOGI(TAG, "ELV1 frame ready: TX GPIO %d, RX GPIO %d, %d baud, max frame len %d",
             CONFIG_FRAME_UART_TX_GPIO, CONFIG_FRAME_UART_RX_GPIO, CONFIG_FRAME_UART_BAUD,
             (int)CONFIG_FRAME_MAX_FRAME_LEN);
    (void)run_self_test();
    xTaskCreate(uart_task, "uart_task", 4096, NULL, 5, NULL);
    xTaskCreate(report_task, "report_task", 4096, NULL, 5, NULL);
}
