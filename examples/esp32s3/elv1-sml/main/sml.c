#include "sml.h"

#define START_SEQ_BYTE 0x1Bu
#define START_SEQ_LEN 4
#define END_SEQ_LEN 4
#define START_BYTE 0x76u
#define END_BYTE 0x0Au
#define LENGTH_LEN 4
#define DIVISOR_LEN 2
#define CRC_LEN 2
#define BODY_TYPE_GET_LIST_RESPONSE 4
#define TLV_LIST 0
#define TLV_INT 1
#define TLV_BOOL 2
#define TLV_OCTET 0

uint16_t sml_crc16_update(uint16_t crc, uint8_t byte)
{
    crc ^= ((uint16_t)byte << 8);
    for (int i = 0; i < 8; i++) {
        crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
    }
    return crc;
}

void sml_decoder_init(sml_decoder_t *decoder, uint8_t *body_buf, size_t body_cap, sml_obis_cb_t cb,
                      void *user)
{
    *decoder = (sml_decoder_t){
        .state = SML_WAIT_START,
        .body = body_buf,
        .body_cap = body_cap,
        .obis_cb = cb,
        .obis_user = user,
    };
}

const sml_stats_t *sml_decoder_stats(const sml_decoder_t *decoder)
{
    return &decoder->stats;
}

static void reset_to_start(sml_decoder_t *decoder)
{
    decoder->state = SML_WAIT_START;
    decoder->start_run = 0;
    decoder->len_idx = 0;
    decoder->divisor_idx = 0;
    decoder->declared_len = 0;
    decoder->body_expected = 0;
    decoder->body_len = 0;
    decoder->crc_idx = 0;
    decoder->crc = 0;
    decoder->end_seq_count = 0;
}

static void fail_frame(sml_decoder_t *decoder, bool crc_failure)
{
    decoder->stats.frames_bad++;
    if (crc_failure) {
        decoder->stats.crc_fail++;
    }
    reset_to_start(decoder);
}

typedef struct {
    const uint8_t *data;
    size_t len;
    size_t pos;
} tlv_t;

static bool tlv_read_header(tlv_t *cursor, uint8_t *type, size_t *length)
{
    if (cursor->pos >= cursor->len) {
        return false;
    }
    uint8_t header = cursor->data[cursor->pos++];
    *type = (uint8_t)(header >> 6);
    size_t field = (size_t)(header & 0x3Fu);
    if (field != 0x3Fu) {
        *length = field;
        return true;
    }
    size_t extended = 0;
    for (;;) {
        if (cursor->pos >= cursor->len) {
            return false;
        }
        uint8_t b = cursor->data[cursor->pos++];
        extended += (size_t)(b & 0x3Fu);
        if (extended > 0xFFFFu) {
            return false;
        }
        if ((b & 0x40u) == 0) {
            break;
        }
    }
    *length = extended;
    return true;
}

static bool tlv_peek_header(tlv_t *cursor, uint8_t *type, size_t *length)
{
    size_t saved = cursor->pos;
    bool ok = tlv_read_header(cursor, type, length);
    cursor->pos = saved;
    return ok;
}

static bool tlv_consume_list(tlv_t *cursor, size_t expected)
{
    uint8_t type;
    size_t length;
    if (!tlv_peek_header(cursor, &type, &length) || type != TLV_LIST || length != expected) {
        return false;
    }
    return tlv_read_header(cursor, &type, &length);
}

static bool tlv_skip(tlv_t *cursor)
{
    uint8_t type;
    size_t length;
    if (!tlv_read_header(cursor, &type, &length) || cursor->pos + length > cursor->len) {
        return false;
    }
    cursor->pos += length;
    return true;
}

static bool tlv_skip_n(tlv_t *cursor, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        if (!tlv_skip(cursor)) {
            return false;
        }
    }
    return true;
}

static bool tlv_read_int(tlv_t *cursor, int64_t *out)
{
    uint8_t type;
    size_t length;
    if (!tlv_read_header(cursor, &type, &length) || type != TLV_INT || length < 1 || length > 8 ||
        cursor->pos + length > cursor->len) {
        return false;
    }
    uint64_t value = 0;
    uint8_t first = cursor->data[cursor->pos];
    for (size_t i = 0; i < length; i++) {
        value = (value << 8) | cursor->data[cursor->pos++];
    }
    if (length < 8 && (first & 0x80u) != 0) {
        value |= (~0ULL << (length * 8));
    }
    *out = (int64_t)value;
    return true;
}

static bool tlv_read_bool(tlv_t *cursor, bool *out)
{
    uint8_t type;
    size_t length;
    if (!tlv_read_header(cursor, &type, &length) || type != TLV_BOOL || length != 1 ||
        cursor->pos + length > cursor->len) {
        return false;
    }
    *out = cursor->data[cursor->pos++] != 0;
    return true;
}

static bool tlv_read_octet(tlv_t *cursor, const uint8_t **out, size_t *out_len)
{
    uint8_t type;
    size_t length;
    if (!tlv_read_header(cursor, &type, &length) || type != TLV_OCTET ||
        cursor->pos + length > cursor->len) {
        return false;
    }
    *out = &cursor->data[cursor->pos];
    *out_len = length;
    cursor->pos += length;
    return true;
}

static bool emit_value(sml_decoder_t *decoder, const uint8_t obis[6], tlv_t *cursor, int32_t scaler,
                       int32_t unit)
{
    uint8_t type;
    size_t length;
    if (!tlv_peek_header(cursor, &type, &length)) {
        return false;
    }
    if (type == TLV_INT) {
        int64_t value;
        if (!tlv_read_int(cursor, &value)) {
            return false;
        }
        decoder->stats.obis_seen++;
        if (decoder->obis_cb != NULL) {
            decoder->obis_cb(decoder->obis_user, obis, value, scaler, unit, NULL, 0);
        }
        return true;
    }
    if (type == TLV_OCTET) {
        const uint8_t *raw;
        size_t raw_len;
        if (!tlv_read_octet(cursor, &raw, &raw_len)) {
            return false;
        }
        decoder->stats.obis_seen++;
        if (decoder->obis_cb != NULL) {
            decoder->obis_cb(decoder->obis_user, obis, 0, scaler, unit, raw, raw_len);
        }
        return true;
    }
    return false;
}

static bool decode_entry(sml_decoder_t *decoder, tlv_t *cursor)
{
    uint8_t type;
    size_t length;
    if (tlv_peek_header(cursor, &type, &length) && type == TLV_LIST && length >= 2 && length <= 5) {
        if (!tlv_read_header(cursor, &type, &length)) {
            return false;
        }
    }
    const uint8_t *obis;
    size_t obis_len;
    if (!tlv_read_octet(cursor, &obis, &obis_len) || obis_len != 6) {
        return false;
    }
    int optional_ints = 0;
    while (optional_ints < 2 && tlv_peek_header(cursor, &type, &length) && type == TLV_INT) {
        int64_t ignored;
        if (!tlv_read_int(cursor, &ignored)) {
            return false;
        }
        optional_ints++;
    }
    if (tlv_peek_header(cursor, &type, &length) && type == TLV_LIST && length == 3) {
        if (!tlv_read_header(cursor, &type, &length)) {
            return false;
        }
        int64_t scaler;
        int64_t unit;
        if (!tlv_read_int(cursor, &scaler) || !tlv_read_int(cursor, &unit) ||
            scaler < -6 || scaler > 6) {
            return false;
        }
        return emit_value(decoder, obis, cursor, (int32_t)scaler, (int32_t)unit);
    }
    return emit_value(decoder, obis, cursor, 0, 0);
}

static bool decode_value_list(sml_decoder_t *decoder, const uint8_t *data, size_t len)
{
    tlv_t cursor = {.data = data, .len = len, .pos = 0};
    bool saw_entry = false;
    while (cursor.pos < cursor.len) {
        if (!decode_entry(decoder, &cursor)) {
            return false;
        }
        saw_entry = true;
    }
    return saw_entry;
}

static bool decode_message(sml_decoder_t *decoder, tlv_t *cursor)
{
    (void)tlv_consume_list(cursor, 4);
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
    bool has_body_list = tlv_peek_header(cursor, &type, &length) && type == TLV_LIST && length >= 2;
    size_t body_elem_count = 0;
    if (has_body_list) {
        if (!tlv_read_header(cursor, &type, &length)) {
            return false;
        }
        body_elem_count = length;
    }
    int64_t body_type;
    if (!tlv_read_int(cursor, &body_type)) {
        return false;
    }
    if (body_type == BODY_TYPE_GET_LIST_RESPONSE) {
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
        if (!decode_value_list(decoder, value_list, value_list_len)) {
            return false;
        }
        if (has_body_list && body_elem_count > 6) {
            if (!tlv_skip_n(cursor, body_elem_count - 6)) {
                return false;
            }
        }
        return true;
    }
    if (!has_body_list || body_elem_count < 1) {
        return false;
    }
    return tlv_skip_n(cursor, body_elem_count - 1);
}

static void decode_body(sml_decoder_t *decoder)
{
    tlv_t cursor = {.data = decoder->body, .len = decoder->body_len, .pos = 0};
    while (cursor.pos < cursor.len) {
        if (!decode_message(decoder, &cursor)) {
            decoder->stats.decode_fail++;
            return;
        }
    }
}

void sml_decoder_feed(sml_decoder_t *decoder, uint8_t byte)
{
    switch (decoder->state) {
    case SML_WAIT_START:
        decoder->start_run = (byte == START_SEQ_BYTE) ? (uint8_t)(decoder->start_run + 1) : 0;
        if (decoder->start_run >= START_SEQ_LEN) {
            decoder->crc = 0;
            for (int i = 0; i < START_SEQ_LEN; i++) {
                decoder->crc = sml_crc16_update(decoder->crc, START_SEQ_BYTE);
            }
            decoder->len_idx = 0;
            decoder->state = SML_LENGTH;
        }
        break;
    case SML_LENGTH:
        decoder->len_buf[decoder->len_idx++] = byte;
        decoder->crc = sml_crc16_update(decoder->crc, byte);
        if (decoder->len_idx == LENGTH_LEN) {
            decoder->declared_len = (uint32_t)decoder->len_buf[0] |
                                   ((uint32_t)decoder->len_buf[1] << 8) |
                                   ((uint32_t)decoder->len_buf[2] << 16) |
                                   ((uint32_t)decoder->len_buf[3] << 24);
            if (decoder->declared_len < DIVISOR_LEN + 1 + 1 + CRC_LEN ||
                decoder->declared_len > (uint32_t)decoder->body_cap + DIVISOR_LEN + 1 + 1 + CRC_LEN) {
                fail_frame(decoder, false);
                break;
            }
            decoder->body_expected = (size_t)decoder->declared_len - (DIVISOR_LEN + 1 + 1 + CRC_LEN);
            decoder->divisor_idx = 0;
            decoder->state = SML_DIVISOR;
        }
        break;
    case SML_DIVISOR:
        decoder->divisor_buf[decoder->divisor_idx++] = byte;
        decoder->crc = sml_crc16_update(decoder->crc, byte);
        if (decoder->divisor_idx == DIVISOR_LEN) {
            if (decoder->divisor_buf[0] != 0x01u || decoder->divisor_buf[1] != 0x01u) {
                fail_frame(decoder, false);
                break;
            }
            decoder->state = SML_START_BYTE;
        }
        break;
    case SML_START_BYTE:
        decoder->crc = sml_crc16_update(decoder->crc, byte);
        if (byte != START_BYTE) {
            fail_frame(decoder, false);
            break;
        }
        decoder->body_len = 0;
        decoder->state = (decoder->body_expected == 0) ? SML_END_BYTE : SML_BODY;
        break;
    case SML_BODY:
        decoder->body[decoder->body_len++] = byte;
        decoder->crc = sml_crc16_update(decoder->crc, byte);
        if (decoder->body_len == decoder->body_expected) {
            decoder->state = SML_END_BYTE;
        }
        break;
    case SML_END_BYTE:
        decoder->crc = sml_crc16_update(decoder->crc, byte);
        if (byte != END_BYTE) {
            fail_frame(decoder, false);
            break;
        }
        decoder->crc_idx = 0;
        decoder->state = SML_CRC;
        break;
    case SML_CRC:
        decoder->crc_buf[decoder->crc_idx++] = byte;
        if (decoder->crc_idx == CRC_LEN) {
            uint16_t received = (uint16_t)decoder->crc_buf[0] | ((uint16_t)decoder->crc_buf[1] << 8);
            if (received != decoder->crc) {
                fail_frame(decoder, true);
                break;
            }
            decoder->end_seq_count = 0;
            decoder->state = SML_END_SEQ;
        }
        break;
    case SML_END_SEQ:
        if (byte != START_SEQ_BYTE) {
            fail_frame(decoder, false);
            break;
        }
        decoder->end_seq_count++;
        if (decoder->end_seq_count >= END_SEQ_LEN) {
            decoder->stats.frames_ok++;
            decode_body(decoder);
            reset_to_start(decoder);
        }
        break;
    }
}
