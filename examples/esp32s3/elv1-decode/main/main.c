#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "sdkconfig.h"

static const char *TAG = "elv1";

#define SML_START_SEQ_BYTE 0x1B
#define SML_START_BYTE 0x76
#define SML_END_BYTE 0x0A
#define SML_START_SEQ_LEN 4
#define SML_END_SEQ_LEN 4
#define SML_LENGTH_LEN 4
#define SML_TRANSPORT_LEN 2
#define SML_CRC_LEN 2

typedef enum {
    PARSER_WAIT_START,
    PARSER_LENGTH,
    PARSER_TRANSPORT,
    PARSER_START_BYTE,
    PARSER_BODY,
    PARSER_END_BYTE,
    PARSER_CRC,
    PARSER_END_SEQ,
} parser_state_t;

typedef struct {
    uint32_t frames_ok;
    uint32_t frames_bad;
    uint32_t crc_fail;
    uint32_t dropped;
    int64_t last_frame_us;
} counters_t;

typedef struct {
    parser_state_t state;
    uint8_t start_run;
    uint8_t len_buf[SML_LENGTH_LEN];
    size_t len_idx;
    uint8_t transport_buf[SML_TRANSPORT_LEN];
    size_t transport_idx;
    uint32_t declared_len;
    size_t body_expected;
    uint8_t body[CONFIG_ELV1_MAX_FRAME_LEN];
    size_t body_len;
    uint8_t crc_buf[SML_CRC_LEN];
    size_t crc_idx;
    uint16_t crc;
    uint8_t end_seq_count;
} parser_t;

static parser_t parser;
static SemaphoreHandle_t counters_mutex;
static counters_t counters;

static uint16_t crc16_update(uint16_t crc, uint8_t byte)
{
    crc ^= ((uint16_t)byte << 8);
    for (int i = 0; i < 8; i++) {
        if (crc & 0x8000) {
            crc = (uint16_t)((crc << 1) ^ 0x1021);
        } else {
            crc = (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static void counters_snapshot(counters_t *out)
{
    if (counters_mutex != NULL && xSemaphoreTake(counters_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        *out = counters;
        xSemaphoreGive(counters_mutex);
    } else {
        *out = counters;
    }
}

static void counters_inc_dropped(void)
{
    if (counters_mutex != NULL && xSemaphoreTake(counters_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        counters.dropped++;
        xSemaphoreGive(counters_mutex);
    }
}

static void counters_record_ok(void)
{
    if (counters_mutex != NULL && xSemaphoreTake(counters_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        counters.frames_ok++;
        counters.last_frame_us = esp_timer_get_time();
        xSemaphoreGive(counters_mutex);
    }
}

static void parser_reset_to_start(void)
{
    parser.state = PARSER_WAIT_START;
    parser.start_run = 0;
    parser.len_idx = 0;
    parser.transport_idx = 0;
    parser.declared_len = 0;
    parser.body_expected = 0;
    parser.body_len = 0;
    parser.crc_idx = 0;
    parser.crc = 0;
    parser.end_seq_count = 0;
}

static void parser_fail(const char *reason, bool crc_failure)
{
    ESP_LOGW(TAG, "frame dropped: %s", reason);
    if (counters_mutex != NULL && xSemaphoreTake(counters_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        counters.frames_bad++;
        if (crc_failure) {
            counters.crc_fail++;
        }
        xSemaphoreGive(counters_mutex);
    }
    parser_reset_to_start();
}

typedef struct {
    const uint8_t *data;
    size_t len;
    size_t pos;
} tlv_cursor_t;

static bool tlv_read_header(tlv_cursor_t *cursor, uint8_t *type, size_t *length)
{
    if (cursor->pos >= cursor->len) {
        return false;
    }
    uint8_t header = cursor->data[cursor->pos++];
    *type = (uint8_t)(header >> 6);
    size_t len_field = (size_t)(header & 0x3F);
    if (len_field != 0x3F) {
        *length = len_field;
        return true;
    }
    size_t extended = 0;
    for (;;) {
        if (cursor->pos >= cursor->len) {
            return false;
        }
        uint8_t b = cursor->data[cursor->pos++];
        extended += (size_t)(b & 0x3F);
        if (extended > 0xFFFF) {
            return false;
        }
        if ((b & 0x40) == 0) {
            break;
        }
    }
    *length = extended;
    return true;
}

static bool tlv_peek_header(tlv_cursor_t *cursor, uint8_t *type, size_t *length)
{
    size_t saved = cursor->pos;
    bool ok = tlv_read_header(cursor, type, length);
    cursor->pos = saved;
    return ok;
}

static bool tlv_consume_list_header(tlv_cursor_t *cursor, size_t expected)
{
    uint8_t type;
    size_t length;
    if (!tlv_peek_header(cursor, &type, &length)) {
        return false;
    }
    if (type != 0 || length != expected) {
        return false;
    }
    return tlv_read_header(cursor, &type, &length);
}

static bool tlv_skip(tlv_cursor_t *cursor)
{
    uint8_t type;
    size_t length;
    if (!tlv_read_header(cursor, &type, &length)) {
        return false;
    }
    if (cursor->pos + length > cursor->len) {
        return false;
    }
    cursor->pos += length;
    return true;
}

static bool tlv_read_int(tlv_cursor_t *cursor, int64_t *out)
{
    uint8_t type;
    size_t length;
    if (!tlv_read_header(cursor, &type, &length)) {
        return false;
    }
    if (type != 1 || length < 1 || length > 8 || cursor->pos + length > cursor->len) {
        return false;
    }
    uint64_t value = 0;
    for (size_t i = 0; i < length; i++) {
        value = (value << 8) | cursor->data[cursor->pos++];
    }
    if (length < 8 && (cursor->data[cursor->pos - length] & 0x80) != 0) {
        value |= (~0ULL << (length * 8));
    }
    *out = (int64_t)value;
    return true;
}

static bool tlv_read_bool(tlv_cursor_t *cursor, bool *out)
{
    uint8_t type;
    size_t length;
    if (!tlv_read_header(cursor, &type, &length)) {
        return false;
    }
    if (type != 2 || length != 1 || cursor->pos + length > cursor->len) {
        return false;
    }
    *out = cursor->data[cursor->pos++] != 0;
    return true;
}

static bool tlv_read_octet(tlv_cursor_t *cursor, const uint8_t **out, size_t *out_len)
{
    uint8_t type;
    size_t length;
    if (!tlv_read_header(cursor, &type, &length)) {
        return false;
    }
    if (type != 0 || cursor->pos + length > cursor->len) {
        return false;
    }
    *out = &cursor->data[cursor->pos];
    *out_len = length;
    cursor->pos += length;
    return true;
}

static const char *unit_name(int32_t unit)
{
    static const struct {
        int32_t unit;
        const char *name;
    } table[] = {
        {27, "V"},
        {29, "A"},
        {30, "Wh"},
        {31, "varh"},
        {32, "var"},
        {33, "W"},
        {34, "VA"},
        {35, "VAh"},
        {36, "J"},
        {37, "W s"},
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

static bool decode_meter_value(tlv_cursor_t *cursor, const uint8_t *obis)
{
    (void)tlv_consume_list_header(cursor, 3);
    int64_t scaler_value;
    int64_t unit_value;
    if (!tlv_read_int(cursor, &scaler_value) || !tlv_read_int(cursor, &unit_value)) {
        return false;
    }
    if (scaler_value < -6 || scaler_value > 6) {
        return false;
    }
    int32_t unit = (int32_t)unit_value;
    const char *name = unit_name(unit);
    uint8_t type;
    size_t length;
    if (!tlv_peek_header(cursor, &type, &length)) {
        return false;
    }
    if (type == 1) {
        int64_t value;
        if (!tlv_read_int(cursor, &value)) {
            return false;
        }
        if (scaler_value >= 0) {
            int64_t scaled = value * pow10_i64((int)scaler_value);
            if (name != NULL) {
                ESP_LOGI(TAG, "OBIS %u-%u:%u.%u.%u*%u %lld %s", obis[0], obis[1], obis[2], obis[3],
                         obis[4], obis[5], (long long)scaled, name);
            } else {
                ESP_LOGI(TAG, "OBIS %u-%u:%u.%u.%u*%u %lld (unit %d)", obis[0], obis[1], obis[2],
                         obis[3], obis[4], obis[5], (long long)scaled, (int)unit);
            }
        } else {
            int digits = (int)(-scaler_value);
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
                ESP_LOGI(TAG, "OBIS %u-%u:%u.%u.%u*%u %s%lld.%s %s", obis[0], obis[1], obis[2],
                         obis[3], obis[4], obis[5], value < 0 ? "-" : "", (long long)(magnitude / divisor),
                         frac, name);
            } else {
                ESP_LOGI(TAG, "OBIS %u-%u:%u.%u.%u*%u %s%lld.%s (unit %d)", obis[0], obis[1], obis[2],
                         obis[3], obis[4], obis[5], value < 0 ? "-" : "", (long long)(magnitude / divisor),
                         frac, (int)unit);
            }
        }
        return true;
    }
    if (type == 0) {
        const uint8_t *bytes;
        size_t bytes_len;
        if (!tlv_read_octet(cursor, &bytes, &bytes_len)) {
            return false;
        }
        char hex[128];
        size_t offset = 0;
        hex[0] = '\0';
        for (size_t i = 0; i < bytes_len; i++) {
            if (offset + 4 >= sizeof(hex)) {
                break;
            }
            offset += (size_t)snprintf(hex + offset, sizeof(hex) - offset, "%02X ", bytes[i]);
        }
        ESP_LOGI(TAG, "OBIS %u-%u:%u.%u.%u*%u value=%s", obis[0], obis[1], obis[2], obis[3], obis[4],
                 obis[5], hex);
        return true;
    }
    return false;
}

static bool decode_meter_entry(tlv_cursor_t *cursor)
{
    uint8_t type;
    size_t length;
    if (tlv_peek_header(cursor, &type, &length) && type == 0 && length >= 2 && length <= 5) {
        tlv_read_header(cursor, &type, &length);
    }
    const uint8_t *obis;
    size_t obis_len;
    if (!tlv_read_octet(cursor, &obis, &obis_len) || obis_len != 6) {
        return false;
    }
    int optional_ints = 0;
    while (optional_ints < 2 && tlv_peek_header(cursor, &type, &length) && type == 1) {
        int64_t ignored;
        if (!tlv_read_int(cursor, &ignored)) {
            return false;
        }
        optional_ints++;
    }
    if (!decode_meter_value(cursor, obis)) {
        return false;
    }
    if (cursor->pos < cursor->len && tlv_peek_header(cursor, &type, &length) && type == 0) {
        const uint8_t *signature;
        size_t signature_len;
        if (!tlv_read_octet(cursor, &signature, &signature_len)) {
            return false;
        }
    }
    return true;
}

static bool decode_value_list(const uint8_t *data, size_t len)
{
    tlv_cursor_t cursor = {.data = data, .len = len, .pos = 0};
    bool saw_entry = false;
    while (cursor.pos < cursor.len) {
        if (!decode_meter_entry(&cursor)) {
            return false;
        }
        saw_entry = true;
    }
    return saw_entry;
}

static bool skip_remaining_tlvs(tlv_cursor_t *cursor, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        if (!tlv_skip(cursor)) {
            return false;
        }
    }
    return true;
}

static bool decode_body(tlv_cursor_t *cursor)
{
    while (cursor->pos < cursor->len) {
        (void)tlv_consume_list_header(cursor, 4);
        const uint8_t *trans_id;
        size_t trans_id_len;
        int64_t group_id;
        bool abort_on_error;
        if (!tlv_read_octet(cursor, &trans_id, &trans_id_len) || !tlv_read_int(cursor, &group_id) ||
            !tlv_read_bool(cursor, &abort_on_error)) {
            return false;
        }
        uint8_t type;
        size_t length;
        bool has_body_list = tlv_peek_header(cursor, &type, &length) && type == 0 && length >= 2;
        size_t body_elem_count = 0;
        if (has_body_list) {
            tlv_read_header(cursor, &type, &length);
            body_elem_count = length;
        }
        int64_t body_type_value;
        if (!tlv_read_int(cursor, &body_type_value)) {
            return false;
        }
        if (body_type_value == 4) {
            const uint8_t *client_id;
            size_t client_id_len;
            const uint8_t *server_id;
            size_t server_id_len;
            const uint8_t *list_name;
            size_t list_name_len;
            int64_t seq_no;
            const uint8_t *value_list;
            size_t value_list_len;
            if (!tlv_read_octet(cursor, &client_id, &client_id_len) ||
                !tlv_read_octet(cursor, &server_id, &server_id_len) ||
                !tlv_read_octet(cursor, &list_name, &list_name_len) || !tlv_read_int(cursor, &seq_no) ||
                !tlv_read_octet(cursor, &value_list, &value_list_len)) {
                return false;
            }
            if (!decode_value_list(value_list, value_list_len)) {
                return false;
            }
            continue;
        }
        if (body_type_value >= 1 && body_type_value <= 8) {
            ESP_LOGI(TAG, "skipping message body type %lld", (long long)body_type_value);
            if (!has_body_list) {
                return false;
            }
            if (!skip_remaining_tlvs(cursor, body_elem_count - 1)) {
                return false;
            }
            continue;
        }
        ESP_LOGW(TAG, "unknown message body type %lld", (long long)body_type_value);
        if (!has_body_list) {
            return false;
        }
        if (!skip_remaining_tlvs(cursor, body_elem_count - 1)) {
            return false;
        }
    }
    return true;
}

static void parser_feed(uint8_t byte)
{
    switch (parser.state) {
    case PARSER_WAIT_START:
        if (byte == SML_START_SEQ_BYTE) {
            parser.start_run++;
        } else {
            parser.start_run = 0;
        }
        if (parser.start_run >= SML_START_SEQ_LEN) {
            uint16_t crc = 0;
            for (int i = 0; i < SML_START_SEQ_LEN; i++) {
                crc = crc16_update(crc, SML_START_SEQ_BYTE);
            }
            parser.crc = crc;
            parser.len_idx = 0;
            parser.state = PARSER_LENGTH;
        }
        break;
    case PARSER_LENGTH:
        parser.len_buf[parser.len_idx++] = byte;
        parser.crc = crc16_update(parser.crc, byte);
        if (parser.len_idx == SML_LENGTH_LEN) {
            parser.declared_len = (uint32_t)parser.len_buf[0] | ((uint32_t)parser.len_buf[1] << 8) |
                                  ((uint32_t)parser.len_buf[2] << 16) | ((uint32_t)parser.len_buf[3] << 24);
            if (parser.declared_len < 6 || parser.declared_len > (uint32_t)CONFIG_ELV1_MAX_FRAME_LEN + 6) {
                parser_fail("bad length", false);
                break;
            }
            parser.body_expected = (size_t)parser.declared_len - 6;
            parser.transport_idx = 0;
            parser.state = PARSER_TRANSPORT;
        }
        break;
    case PARSER_TRANSPORT:
        parser.transport_buf[parser.transport_idx++] = byte;
        parser.crc = crc16_update(parser.crc, byte);
        if (parser.transport_idx == SML_TRANSPORT_LEN) {
            if (parser.transport_buf[0] != 0x01 || parser.transport_buf[1] != 0x01) {
                parser_fail("bad transport divisor", false);
                break;
            }
            parser.state = PARSER_START_BYTE;
        }
        break;
    case PARSER_START_BYTE:
        parser.crc = crc16_update(parser.crc, byte);
        if (byte != SML_START_BYTE) {
            parser_fail("bad start byte", false);
            break;
        }
        parser.body_len = 0;
        parser.state = parser.body_expected == 0 ? PARSER_END_BYTE : PARSER_BODY;
        break;
    case PARSER_BODY:
        parser.body[parser.body_len++] = byte;
        parser.crc = crc16_update(parser.crc, byte);
        if (parser.body_len == parser.body_expected) {
            parser.state = PARSER_END_BYTE;
        }
        break;
    case PARSER_END_BYTE:
        parser.crc = crc16_update(parser.crc, byte);
        if (byte != SML_END_BYTE) {
            parser_fail("bad end byte", false);
            break;
        }
        parser.crc_idx = 0;
        parser.state = PARSER_CRC;
        break;
    case PARSER_CRC:
        parser.crc_buf[parser.crc_idx++] = byte;
        if (parser.crc_idx == SML_CRC_LEN) {
            uint16_t received = (uint16_t)parser.crc_buf[0] | ((uint16_t)parser.crc_buf[1] << 8);
            if (received != parser.crc) {
                parser_fail("crc mismatch", true);
                break;
            }
            parser.end_seq_count = 0;
            parser.state = PARSER_END_SEQ;
        }
        break;
    case PARSER_END_SEQ:
        if (byte != SML_START_SEQ_BYTE) {
            parser_fail("bad end sequence", false);
            break;
        }
        parser.end_seq_count++;
        if (parser.end_seq_count >= SML_END_SEQ_LEN) {
            counters_record_ok();
            parser.state = PARSER_WAIT_START;
            parser.start_run = 0;
            tlv_cursor_t cursor = {.data = parser.body, .len = parser.body_len, .pos = 0};
            if (!decode_body(&cursor)) {
                counters_inc_dropped();
                ESP_LOGW(TAG, "frame dropped: SML decode failed");
            }
        }
        break;
    }
}

typedef struct {
    uint8_t buf[512];
    size_t len;
} build_t;

static void build_append(build_t *build, uint8_t byte)
{
    build->buf[build->len++] = byte;
}

static void build_append_bytes(build_t *build, const uint8_t *bytes, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        build_append(build, bytes[i]);
    }
}

static bool run_self_test(void)
{
    counters_t before;
    counters_snapshot(&before);

    build_t entry = {.len = 0};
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

    build_t body = {.len = 0};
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

    build_t frame = {.len = 0};
    for (int i = 0; i < SML_START_SEQ_LEN; i++) {
        build_append(&frame, SML_START_SEQ_BYTE);
    }
    uint32_t declared = (uint32_t)SML_TRANSPORT_LEN + 1 + (uint32_t)body.len + 1 + SML_CRC_LEN;
    build_append(&frame, (uint8_t)(declared & 0xFF));
    build_append(&frame, (uint8_t)((declared >> 8) & 0xFF));
    build_append(&frame, (uint8_t)((declared >> 16) & 0xFF));
    build_append(&frame, (uint8_t)((declared >> 24) & 0xFF));
    build_append(&frame, 0x01);
    build_append(&frame, 0x01);
    build_append(&frame, SML_START_BYTE);
    build_append_bytes(&frame, body.buf, body.len);
    build_append(&frame, SML_END_BYTE);
    uint16_t crc = 0;
    for (size_t i = 0; i < frame.len; i++) {
        crc = crc16_update(crc, frame.buf[i]);
    }
    build_append(&frame, (uint8_t)(crc & 0xFF));
    build_append(&frame, (uint8_t)((crc >> 8) & 0xFF));
    for (int i = 0; i < SML_END_SEQ_LEN; i++) {
        build_append(&frame, SML_START_SEQ_BYTE);
    }

    for (size_t i = 0; i < frame.len; i++) {
        parser_feed(frame.buf[i]);
    }

    counters_t after;
    counters_snapshot(&after);
    bool pass = after.frames_ok == before.frames_ok + 1 && after.dropped == before.dropped &&
                after.crc_fail == before.crc_fail;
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
                parser_feed(buf[i]);
            }
        }
    }
}

static void heartbeat_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_ELV1_REPORT_INTERVAL_S * 1000));
        counters_t snapshot;
        counters_snapshot(&snapshot);
        ESP_LOGI(TAG, "frames_ok=%u frames_bad=%u crc_fail=%u dropped=%u last_frame_us=%lld",
                 (unsigned)snapshot.frames_ok, (unsigned)snapshot.frames_bad, (unsigned)snapshot.crc_fail,
                 (unsigned)snapshot.dropped, (long long)snapshot.last_frame_us);
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_ELV1_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_ELV1_UART_TX_GPIO, CONFIG_ELV1_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    counters_mutex = xSemaphoreCreateMutex();
    ESP_LOGI(TAG, "ELV1 decode ready: TX GPIO %d, RX GPIO %d, %d baud, max frame %d bytes",
             CONFIG_ELV1_UART_TX_GPIO, CONFIG_ELV1_UART_RX_GPIO, CONFIG_ELV1_UART_BAUD,
             CONFIG_ELV1_MAX_FRAME_LEN);
    (void)run_self_test();
    xTaskCreate(uart_task, "uart_task", 4096, NULL, 5, NULL);
    xTaskCreate(heartbeat_task, "heartbeat_task", 4096, NULL, 5, NULL);
}
