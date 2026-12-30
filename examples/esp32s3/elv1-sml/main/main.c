#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "sml.h"

static const char *TAG = "elv1_sml";

static uint8_t body_buf[CONFIG_SML_MAX_FRAME_LEN];
static sml_decoder_t decoder;

static const char *unit_name(int32_t unit)
{
    static const struct {
        int32_t unit;
        const char *name;
    } table[] = {
        {27, "V"}, {29, "A"}, {30, "Wh"}, {31, "varh"}, {32, "var"},
        {33, "W"}, {34, "VA"}, {35, "VAh"}, {36, "J"}, {37, "W s"},
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if (table[i].unit == unit) {
            return table[i].name;
        }
    }
    return NULL;
}

static int64_t pow10_i64(int exponent)
{
    int64_t result = 1;
    for (int i = 0; i < exponent; i++) {
        result *= 10;
    }
    return result;
}

static void print_obis(void *user, const uint8_t obis[6], int64_t value, int32_t scaler, int32_t unit,
                       const uint8_t *raw, size_t raw_len)
{
    (void)user;
    const char *name = unit_name(unit);
    if (raw != NULL) {
        char hex[128];
        size_t offset = 0;
        hex[0] = '\0';
        for (size_t i = 0; i < raw_len && offset + 4 < sizeof(hex); i++) {
            offset += (size_t)snprintf(hex + offset, sizeof(hex) - offset, "%02X ", raw[i]);
        }
        ESP_LOGI(TAG, "OBIS %u-%u:%u.%u.%u*%u value=%s", obis[0], obis[1], obis[2], obis[3], obis[4],
                 obis[5], hex);
        return;
    }
    if (scaler >= 0) {
        int64_t scaled = value * pow10_i64((int)scaler);
        if (name != NULL) {
            ESP_LOGI(TAG, "OBIS %u-%u:%u.%u.%u*%u %lld %s", obis[0], obis[1], obis[2], obis[3],
                     obis[4], obis[5], (long long)scaled, name);
        } else {
            ESP_LOGI(TAG, "OBIS %u-%u:%u.%u.%u*%u %lld (unit %d)", obis[0], obis[1], obis[2],
                     obis[3], obis[4], obis[5], (long long)scaled, (int)unit);
        }
        return;
    }
    int digits = (int)(-scaler);
    int64_t divisor = pow10_i64(digits);
    int64_t magnitude = value < 0 ? -value : value;
    char frac[8];
    int64_t rem = magnitude % divisor;
    for (int i = digits - 1; i >= 0; i--) {
        frac[i] = (char)('0' + (rem % 10));
        rem /= 10;
    }
    frac[digits] = '\0';
    if (name != NULL) {
        ESP_LOGI(TAG, "OBIS %u-%u:%u.%u.%u*%u %s%lld.%s %s", obis[0], obis[1], obis[2], obis[3],
                 obis[4], obis[5], value < 0 ? "-" : "", (long long)(magnitude / divisor), frac, name);
    } else {
        ESP_LOGI(TAG, "OBIS %u-%u:%u.%u.%u*%u %s%lld.%s (unit %d)", obis[0], obis[1], obis[2],
                 obis[3], obis[4], obis[5], value < 0 ? "-" : "", (long long)(magnitude / divisor),
                 frac, (int)unit);
    }
}

typedef struct {
    uint8_t buf[512];
    size_t len;
} builder_t;

static void build_append(builder_t *build, uint8_t byte)
{
    build->buf[build->len++] = byte;
}

static void build_append_bytes(builder_t *build, const uint8_t *bytes, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        build_append(build, bytes[i]);
    }
}

static bool run_self_test(void)
{
    sml_stats_t before = *sml_decoder_stats(&decoder);

    builder_t entry = {.len = 0};
    build_append(&entry, 0x02);
    build_append(&entry, 0x06);
    static const uint8_t obis[] = {0x01, 0x00, 0x01, 0x08, 0x00, 0xFF};
    build_append_bytes(&entry, obis, sizeof(obis));
    build_append(&entry, 0x03);
    build_append(&entry, 0x41);
    build_append(&entry, 0xFF);
    build_append(&entry, 0x44);
    static const uint8_t unit_bytes[] = {0x00, 0x00, 0x00, 0x1E};
    build_append_bytes(&entry, unit_bytes, sizeof(unit_bytes));
    build_append(&entry, 0x42);
    static const uint8_t value_bytes[] = {0x30, 0x39};
    build_append_bytes(&entry, value_bytes, sizeof(value_bytes));

    builder_t body = {.len = 0};
    build_append(&body, 0x04);
    build_append(&body, 0x08);
    static const uint8_t trans_id[] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
    build_append_bytes(&body, trans_id, sizeof(trans_id));
    build_append(&body, 0x41);
    build_append(&body, 0x01);
    build_append(&body, 0x81);
    build_append(&body, 0x00);
    build_append(&body, 0x06);
    build_append(&body, 0x41);
    build_append(&body, 0x04);
    build_append(&body, 0x02);
    static const uint8_t client_id[] = {0x01, 0x02};
    build_append_bytes(&body, client_id, sizeof(client_id));
    build_append(&body, 0x04);
    static const uint8_t server_id[] = {0x01, 0x02, 0x03, 0x04};
    build_append_bytes(&body, server_id, sizeof(server_id));
    build_append(&body, 0x02);
    static const uint8_t list_name[] = {0x01, 0x01};
    build_append_bytes(&body, list_name, sizeof(list_name));
    build_append(&body, 0x41);
    build_append(&body, 0x01);
    build_append(&body, (uint8_t)entry.len);
    build_append_bytes(&body, entry.buf, entry.len);

    builder_t frame = {.len = 0};
    for (int i = 0; i < 4; i++) {
        build_append(&frame, 0x1B);
    }
    uint32_t declared = 2u + 1u + (uint32_t)body.len + 1u + 2u;
    build_append(&frame, (uint8_t)(declared & 0xFF));
    build_append(&frame, (uint8_t)((declared >> 8) & 0xFF));
    build_append(&frame, (uint8_t)((declared >> 16) & 0xFF));
    build_append(&frame, (uint8_t)((declared >> 24) & 0xFF));
    build_append(&frame, 0x01);
    build_append(&frame, 0x01);
    build_append(&frame, 0x76);
    build_append_bytes(&frame, body.buf, body.len);
    build_append(&frame, 0x0A);
    uint16_t crc = 0;
    for (size_t i = 0; i < frame.len; i++) {
        crc = sml_crc16_update(crc, frame.buf[i]);
    }
    build_append(&frame, (uint8_t)(crc & 0xFF));
    build_append(&frame, (uint8_t)((crc >> 8) & 0xFF));
    for (int i = 0; i < 4; i++) {
        build_append(&frame, 0x1B);
    }

    for (size_t i = 0; i < frame.len; i++) {
        sml_decoder_feed(&decoder, frame.buf[i]);
    }

    sml_stats_t after = *sml_decoder_stats(&decoder);
    bool pass = after.frames_ok == before.frames_ok + 1 && after.obis_seen == before.obis_seen + 1 &&
                after.crc_fail == before.crc_fail && after.decode_fail == before.decode_fail;
    ESP_LOGI(TAG, "self-test %s", pass ? "PASS" : "FAIL");
    return pass;
}

static void uart_task(void *arg)
{
    (void)arg;
    uint8_t buf[128];
    for (;;) {
        int n = uart_read_bytes(UART_NUM_1, buf, sizeof(buf), pdMS_TO_TICKS(100));
        if (n > 0) {
            for (int i = 0; i < n; i++) {
                sml_decoder_feed(&decoder, buf[i]);
            }
        }
    }
}

static void report_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_SML_REPORT_INTERVAL_S * 1000));
        const sml_stats_t *stats = sml_decoder_stats(&decoder);
        ESP_LOGI(TAG,
                 "frames_ok=%u frames_bad=%u crc_fail=%u decode_fail=%u obis_seen=%u last_frame_us=%lld",
                 (unsigned)stats->frames_ok, (unsigned)stats->frames_bad, (unsigned)stats->crc_fail,
                 (unsigned)stats->decode_fail, (unsigned)stats->obis_seen,
                 (long long)esp_timer_get_time());
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_SML_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_SML_UART_TX_GPIO, CONFIG_SML_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    sml_decoder_init(&decoder, body_buf, sizeof(body_buf), print_obis, NULL);
    ESP_LOGI(TAG, "ELV1 SML ready: TX GPIO %d, RX GPIO %d, %d baud, max frame %d bytes",
             CONFIG_SML_UART_TX_GPIO, CONFIG_SML_UART_RX_GPIO, CONFIG_SML_UART_BAUD,
             CONFIG_SML_MAX_FRAME_LEN);
    (void)run_self_test();
    xTaskCreate(uart_task, "uart_task", 4096, NULL, 5, NULL);
    xTaskCreate(report_task, "report_task", 4096, NULL, 5, NULL);
}
