#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "crc_check.h"
#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "elv1_crc";

static crc_check_t checker;

static void on_frame(void *user, const crc_frame_result_t *result)
{
    (void)user;
    ESP_LOGI(TAG, "frame len=%u computed=0x%04X expected=0x%04X %s", (unsigned)result->declared_len,
             (unsigned)result->computed_crc, (unsigned)result->expected_crc,
             result->ok ? "OK" : "FAIL");
}

typedef struct {
    int calls;
    bool last_ok;
} capture_t;

static void capture_frame(void *user, const crc_frame_result_t *result)
{
    capture_t *capture = (capture_t *)user;
    capture->calls++;
    capture->last_ok = result->ok;
}

static size_t build_frame(uint8_t *out, const uint8_t *body, size_t body_len)
{
    size_t pos = 0;
    uint32_t declared_len = (uint32_t)(body_len + 6);
    for (int i = 0; i < 4; i++) {
        out[pos++] = 0x1B;
    }
    for (int i = 0; i < 4; i++) {
        out[pos++] = (uint8_t)(declared_len >> (8 * i));
    }
    out[pos++] = 0x01;
    out[pos++] = 0x01;
    out[pos++] = 0x76;
    memcpy(out + pos, body, body_len);
    pos += body_len;
    out[pos++] = 0x0A;
    uint16_t crc = 0;
    for (size_t i = 0; i < pos; i++) {
        crc = crc16_ccitt_update(crc, out[i]);
    }
    out[pos++] = (uint8_t)(crc & 0xFF);
    out[pos++] = (uint8_t)(crc >> 8);
    for (int i = 0; i < 4; i++) {
        out[pos++] = 0x1B;
    }
    return pos;
}

static bool run_self_test(void)
{
    static const uint8_t body[] = {0x42, 0x00, 0x2A};

    bool known_ok = crc16_ccitt((const uint8_t *)"123456789", 9) == 0x31C3;

    crc_check_t local;
    capture_t capture = {0};
    crc_check_init(&local, CONFIG_CRC_MAX_FRAME_LEN, capture_frame, &capture);

    uint8_t frame[64];
    size_t frame_len = build_frame(frame, body, sizeof(body));
    crc_check_stats_t before = *crc_check_stats(&local);
    for (size_t i = 0; i < frame_len; i++) {
        crc_check_feed(&local, frame[i]);
    }
    crc_check_stats_t after_valid = *crc_check_stats(&local);
    bool valid_ok = known_ok && capture.calls == 1 && capture.last_ok &&
                    after_valid.frames_ok == before.frames_ok + 1;

    frame[frame_len - 6] ^= 0x01;
    crc_check_stats_t before_bad = *crc_check_stats(&local);
    for (size_t i = 0; i < frame_len; i++) {
        crc_check_feed(&local, frame[i]);
    }
    crc_check_stats_t after_bad = *crc_check_stats(&local);
    bool bad_ok = capture.calls == 2 && !capture.last_ok &&
                  after_bad.crc_fail == before_bad.crc_fail + 1;

    bool pass = valid_ok && bad_ok;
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
            crc_check_feed(&checker, buf[i]);
        }
    }
}

static void report_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_CRC_REPORT_INTERVAL_S * 1000));
        const crc_check_stats_t *stats = crc_check_stats(&checker);
        ESP_LOGI(TAG,
                 "frames_ok=%u frames_bad=%u crc_fail=%u bad_length=%u bad_framing=%u "
                 "last_report_us=%lld",
                 (unsigned)stats->frames_ok, (unsigned)stats->frames_bad,
                 (unsigned)stats->crc_fail, (unsigned)stats->bad_length,
                 (unsigned)stats->bad_framing, (long long)esp_timer_get_time());
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_CRC_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_CRC_UART_TX_GPIO, CONFIG_CRC_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    crc_check_init(&checker, CONFIG_CRC_MAX_FRAME_LEN, on_frame, NULL);
    ESP_LOGI(TAG, "ELV1 CRC ready: TX GPIO %d, RX GPIO %d, %d baud, max frame len %d",
             CONFIG_CRC_UART_TX_GPIO, CONFIG_CRC_UART_RX_GPIO, CONFIG_CRC_UART_BAUD,
             (int)CONFIG_CRC_MAX_FRAME_LEN);
    (void)run_self_test();
    xTaskCreate(uart_task, "uart_task", 4096, NULL, 5, NULL);
    xTaskCreate(report_task, "report_task", 4096, NULL, 5, NULL);
}
