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
#include "tlv.h"

static const char *TAG = "elv1_tlv";

static uint8_t acc_buf[CONFIG_TLV_BUFFER_LEN];
static size_t acc_len;
static tlv_stats_t stats;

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
    int calls;
    int64_t value;
    int32_t scaler;
    int32_t unit;
    uint8_t obis[6];
} capture_t;

static void capture_obis(void *user, const uint8_t obis[6], int64_t value, int32_t scaler, int32_t unit,
                         const uint8_t *raw, size_t raw_len)
{
    (void)raw;
    (void)raw_len;
    capture_t *capture = (capture_t *)user;
    capture->calls++;
    capture->value = value;
    capture->scaler = scaler;
    capture->unit = unit;
    memcpy(capture->obis, obis, 6);
}

static bool run_self_test(void)
{
    static const uint8_t entry[] = {0x02, 0x06, 0x01, 0x00, 0x01, 0x08, 0x00, 0xFF, 0x03, 0x41, 0xFF,
                                    0x44, 0x00, 0x00, 0x00, 0x1E, 0x42, 0x30, 0x39};
    static const uint8_t bad_obis_entry[] = {0x02, 0x06, 0x09, 0x00, 0x01, 0x08, 0x00, 0xFF, 0x03, 0x41,
                                             0xFF, 0x44, 0x00, 0x00, 0x00, 0x1E, 0x42, 0x30, 0x39};
    static const uint8_t truncated_ext[] = {0x7F};

    tlv_stats_t valid_stats = {0};
    capture_t capture = {0};
    size_t consumed = 0;
    tlv_status_t status =
        tlv_extract_obis(entry, sizeof(entry), capture_obis, &capture, &valid_stats, &consumed);
    bool valid_ok = status == TLV_OK && consumed == sizeof(entry) && valid_stats.obis_seen == 1 &&
                    capture.calls == 1 && capture.value == 12345 && capture.scaler == -1 &&
                    capture.unit == 30;

    tlv_stats_t truncated_stats = {0};
    tlv_status_t truncated_status = tlv_extract_obis(truncated_ext, sizeof(truncated_ext), capture_obis,
                                                     &capture, &truncated_stats, &consumed);
    bool truncated_ok = truncated_status == TLV_TRUNCATED && consumed == 0;

    tlv_stats_t bad_stats = {0};
    (void)tlv_extract_obis(bad_obis_entry, sizeof(bad_obis_entry), capture_obis, &capture, &bad_stats,
                           &consumed);
    bool bad_ok = bad_stats.bad_obis >= 1;

    bool pass = valid_ok && truncated_ok && bad_ok;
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
            if (acc_len >= sizeof(acc_buf)) {
                memmove(acc_buf, acc_buf + 1, acc_len - 1);
                acc_len--;
            }
            acc_buf[acc_len++] = buf[i];
        }
        tlv_stats_t local_stats = stats;
        size_t consumed = 0;
        tlv_status_t status = tlv_extract_obis(acc_buf, acc_len, print_obis, NULL, &local_stats, &consumed);
        stats = local_stats;
        if (consumed > 0) {
            memmove(acc_buf, acc_buf + consumed, acc_len - consumed);
            acc_len -= consumed;
        }
        if (status == TLV_TRUNCATED && acc_len >= sizeof(acc_buf)) {
            memmove(acc_buf, acc_buf + 1, acc_len - 1);
            acc_len--;
            tlv_stats_t retry_stats = stats;
            size_t retry_consumed = 0;
            (void)tlv_extract_obis(acc_buf, acc_len, print_obis, NULL, &retry_stats, &retry_consumed);
            stats = retry_stats;
            if (retry_consumed > 0) {
                memmove(acc_buf, acc_buf + retry_consumed, acc_len - retry_consumed);
                acc_len -= retry_consumed;
            }
        }
    }
}

static void report_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_TLV_REPORT_INTERVAL_S * 1000));
        ESP_LOGI(TAG,
                 "records_seen=%u obis_seen=%u bad_type=%u truncated=%u bad_length=%u bad_obis=%u "
                 "time_us=%lld",
                 (unsigned)stats.records_seen, (unsigned)stats.obis_seen, (unsigned)stats.bad_type,
                 (unsigned)stats.truncated, (unsigned)stats.bad_length, (unsigned)stats.bad_obis,
                 (long long)esp_timer_get_time());
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_TLV_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_TLV_UART_TX_GPIO, CONFIG_TLV_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    ESP_LOGI(TAG, "ELV1 TLV ready: TX GPIO %d, RX GPIO %d, %d baud, buffer %d bytes",
             CONFIG_TLV_UART_TX_GPIO, CONFIG_TLV_UART_RX_GPIO, CONFIG_TLV_UART_BAUD,
             (int)CONFIG_TLV_BUFFER_LEN);
    (void)run_self_test();
    xTaskCreate(uart_task, "uart_task", 4096, NULL, 5, NULL);
    xTaskCreate(report_task, "report_task", 4096, NULL, 5, NULL);
}
