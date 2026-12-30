#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "obis.h"

static const char *TAG = "elv1_obis";

static char line_buf[CONFIG_OBIS_LINE_LEN];
static size_t line_len;
static bool line_overflow;
static obis_stats_t stats;

typedef struct {
    obis_code_t code;
    double value;
    bool has_value;
} latest_entry_t;

static latest_entry_t latest[32];

static const char *status_name(obis_status_t status)
{
    switch (status) {
    case OBIS_OK:
        return "OK";
    case OBIS_BAD_CODE:
        return "BAD_CODE";
    case OBIS_UNKNOWN_REGISTER:
        return "UNKNOWN_REGISTER";
    case OBIS_BAD_VALUE:
        return "BAD_VALUE";
    case OBIS_BAD_UNIT:
        return "BAD_UNIT";
    case OBIS_OUT_OF_RANGE:
        return "OUT_OF_RANGE";
    }
    return "UNKNOWN";
}

static bool code_equal(const obis_code_t *x, const obis_code_t *y)
{
    return x->a == y->a && x->b == y->b && x->c == y->c && x->d == y->d && x->e == y->e &&
           x->f == y->f;
}

static void remember_value(const obis_value_t *value)
{
    for (size_t i = 0; i < sizeof(latest) / sizeof(latest[0]); i++) {
        if (latest[i].has_value && code_equal(&latest[i].code, &value->code)) {
            latest[i].value = value->value;
            return;
        }
    }
    for (size_t i = 0; i < sizeof(latest) / sizeof(latest[0]); i++) {
        if (!latest[i].has_value) {
            latest[i].code = value->code;
            latest[i].value = value->value;
            latest[i].has_value = true;
            return;
        }
    }
}

static bool latest_for(const obis_code_t *code, double *value_out)
{
    for (size_t i = 0; i < sizeof(latest) / sizeof(latest[0]); i++) {
        if (latest[i].has_value && code_equal(&latest[i].code, code)) {
            *value_out = latest[i].value;
            return true;
        }
    }
    return false;
}

static void handle_line(const char *line)
{
    obis_value_t value;
    const obis_register_t *reg = NULL;
    obis_status_t status = obis_parse_line(line, &value, &reg);
    stats.lines_seen++;
    switch (status) {
    case OBIS_OK:
        stats.accepted++;
        remember_value(&value);
        {
            char code_text[32];
            obis_format_code(code_text, sizeof(code_text), &value.code);
            ESP_LOGI(TAG, "OBIS %s name=%s value=%.3f unit=%s", code_text, reg->name, value.value,
                     reg->unit);
        }
        break;
    case OBIS_UNKNOWN_REGISTER:
        stats.unknown++;
        break;
    case OBIS_BAD_CODE:
        stats.bad_code++;
        break;
    case OBIS_BAD_VALUE:
        stats.bad_value++;
        break;
    case OBIS_BAD_UNIT:
        stats.bad_unit++;
        break;
    case OBIS_OUT_OF_RANGE:
        stats.out_of_range++;
        break;
    }
    if (status != OBIS_OK) {
        ESP_LOGI(TAG, "OBIS reject reason=%s line=%s", status_name(status), line);
    }
}

static bool expect_ok(const char *line, double expect_value)
{
    obis_value_t value;
    const obis_register_t *reg = NULL;
    return obis_parse_line(line, &value, &reg) == OBIS_OK && reg != NULL &&
           value.value > expect_value - 1e-9 && value.value < expect_value + 1e-9;
}

static bool expect_status(const char *line, obis_status_t want)
{
    obis_value_t value;
    const obis_register_t *reg = NULL;
    return obis_parse_line(line, &value, &reg) == want;
}

static bool run_self_test(void)
{
    bool pass = obis_register_count() == 12 && expect_ok("1-0:1.8.0*255 1234.5 Wh", 1234.5) &&
                expect_ok("OBIS 1-0:1.7.0*255 -12.5 W", -12.5) &&
                expect_ok("1-0:21.7.0*255 230.1 V", 230.1) && expect_ok("1-0:31.7.0*255 10.25 A", 10.25) &&
                expect_status("1-0:99.7.0*255 1.0 W", OBIS_UNKNOWN_REGISTER) &&
                expect_status("1-0:1.8.0*255 1.0 wh", OBIS_BAD_UNIT) &&
                expect_status("1-0:21.7.0*255 600 V", OBIS_OUT_OF_RANGE) &&
                expect_status("1-0:1.8.0*256 1 Wh", OBIS_BAD_CODE);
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
            uint8_t ch = buf[i];
            if (ch == '\n') {
                if (!line_overflow && line_len > 0) {
                    line_buf[line_len] = '\0';
                    handle_line(line_buf);
                }
                line_len = 0;
                line_overflow = false;
            } else if (ch == '\r') {
                continue;
            } else if (line_overflow) {
                continue;
            } else if (line_len + 1 < sizeof(line_buf)) {
                line_buf[line_len++] = (char)ch;
            } else {
                line_overflow = true;
            }
        }
    }
}

static void report_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_OBIS_REPORT_INTERVAL_S * 1000));
        ESP_LOGI(TAG,
                 "stats lines_seen=%u accepted=%u unknown=%u bad_code=%u bad_value=%u bad_unit=%u "
                 "out_of_range=%u",
                 (unsigned)stats.lines_seen, (unsigned)stats.accepted, (unsigned)stats.unknown,
                 (unsigned)stats.bad_code, (unsigned)stats.bad_value, (unsigned)stats.bad_unit,
                 (unsigned)stats.out_of_range);
        for (size_t i = 0; i < obis_register_count(); i++) {
            const obis_register_t *reg = obis_register_at(i);
            if (reg == NULL) {
                continue;
            }
            char code_text[32];
            double value;
            obis_format_code(code_text, sizeof(code_text), &reg->code);
            if (latest_for(&reg->code, &value)) {
                ESP_LOGI(TAG, "OBIS %s name=%s value=%.3f unit=%s", code_text, reg->name, value,
                         reg->unit);
            } else {
                ESP_LOGI(TAG, "OBIS %s name=%s unit=%s no-data", code_text, reg->name, reg->unit);
            }
        }
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_OBIS_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_OBIS_UART_TX_GPIO, CONFIG_OBIS_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    ESP_LOGI(TAG, "ELV1 OBIS ready: TX GPIO %d, RX GPIO %d, %d baud, line %d bytes",
             CONFIG_OBIS_UART_TX_GPIO, CONFIG_OBIS_UART_RX_GPIO, CONFIG_OBIS_UART_BAUD,
             (int)CONFIG_OBIS_LINE_LEN);
    (void)run_self_test();
    xTaskCreate(uart_task, "uart_task", 4096, NULL, 5, NULL);
    xTaskCreate(report_task, "report_task", 4096, NULL, 5, NULL);
}
