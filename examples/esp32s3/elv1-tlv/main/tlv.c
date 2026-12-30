#include <stdbool.h>
#include <string.h>

#include "tlv.h"

static tlv_status_t parse_header_at(const uint8_t *data, size_t len, size_t pos, tlv_record_t *rec)
{
    if (pos >= len) {
        return TLV_TRUNCATED;
    }
    uint8_t first = data[pos];
    uint8_t type = (uint8_t)(first >> 6);
    if (type == 3) {
        return TLV_BAD_TYPE;
    }
    size_t field = (size_t)(first & 0x3Fu);
    size_t header_len = 1;
    size_t length;
    if (field != 0x3Fu) {
        length = field;
    } else {
        length = 0;
        for (;;) {
            if (pos + header_len >= len) {
                return TLV_TRUNCATED;
            }
            uint8_t byte = data[pos + header_len];
            header_len++;
            length += (size_t)(byte & 0x3Fu);
            if (length > 0xFFFFu) {
                return TLV_BAD_LENGTH;
            }
            if ((byte & 0x40u) == 0) {
                break;
            }
        }
    }
    if (type == 1 && (length == 0 || length > 8)) {
        return TLV_BAD_LENGTH;
    }
    if (type == 2 && length != 1) {
        return TLV_BAD_LENGTH;
    }
    if (length > len - (pos + header_len)) {
        return TLV_TRUNCATED;
    }
    rec->type = type;
    rec->length = length;
    rec->payload = data + pos + header_len;
    rec->header_len = header_len;
    return TLV_OK;
}

static tlv_status_t tlv_read_header(tlv_cursor_t *cur, tlv_record_t *rec)
{
    tlv_status_t status = parse_header_at(cur->data, cur->len, cur->pos, rec);
    if (status == TLV_OK) {
        cur->pos += rec->header_len;
    }
    return status;
}

static tlv_status_t tlv_peek_header(tlv_cursor_t *cur, tlv_record_t *rec)
{
    return parse_header_at(cur->data, cur->len, cur->pos, rec);
}

static tlv_status_t tlv_read_int(tlv_cursor_t *cur, int64_t *out)
{
    tlv_record_t rec;
    tlv_status_t status = tlv_read_header(cur, &rec);
    if (status != TLV_OK) {
        return status;
    }
    if (rec.type != 1) {
        return TLV_BAD_TYPE;
    }
    uint64_t value = 0;
    for (size_t i = 0; i < rec.length; i++) {
        value = (value << 8) | cur->data[cur->pos + i];
    }
    if (rec.length < 8 && (cur->data[cur->pos] & 0x80u) != 0) {
        value |= (~0ULL << (rec.length * 8));
    }
    cur->pos += rec.length;
    *out = (int64_t)value;
    return TLV_OK;
}

static tlv_status_t tlv_read_octet(tlv_cursor_t *cur, const uint8_t **out, size_t *out_len)
{
    tlv_record_t rec;
    tlv_status_t status = tlv_read_header(cur, &rec);
    if (status != TLV_OK) {
        return status;
    }
    if (rec.type != 0) {
        return TLV_BAD_TYPE;
    }
    *out = rec.payload;
    *out_len = rec.length;
    cur->pos += rec.length;
    return TLV_OK;
}

static tlv_status_t tlv_skip(tlv_cursor_t *cur, size_t count)
{
    if (count > cur->len - cur->pos) {
        return TLV_TRUNCATED;
    }
    cur->pos += count;
    return TLV_OK;
}

tlv_status_t tlv_walk_buffer(const uint8_t *data, size_t len, tlv_record_cb_t cb, void *user,
                             tlv_stats_t *stats, size_t *consumed)
{
    tlv_stats_t dummy;
    if (stats == NULL) {
        stats = &dummy;
    }
    if (consumed != NULL) {
        *consumed = 0;
    }
    tlv_cursor_t cur = {.data = data, .len = len, .pos = 0};
    while (cur.pos < cur.len) {
        size_t start = cur.pos;
        tlv_record_t rec;
        tlv_status_t status = tlv_read_header(&cur, &rec);
        if (status == TLV_TRUNCATED) {
            stats->truncated++;
            if (consumed != NULL) {
                *consumed = start;
            }
            return TLV_TRUNCATED;
        }
        if (status == TLV_BAD_TYPE) {
            stats->bad_type++;
            cur.pos = start + 1;
            continue;
        }
        if (status == TLV_BAD_LENGTH) {
            stats->bad_length++;
            cur.pos = start + 1;
            continue;
        }
        if (cb != NULL) {
            cb(user, &rec);
        }
        stats->records_seen++;
        (void)tlv_skip(&cur, rec.length);
    }
    if (consumed != NULL) {
        *consumed = cur.pos;
    }
    return TLV_OK;
}

typedef struct {
    uint8_t obis[6];
    int64_t value;
    int32_t scaler;
    int32_t unit;
    const uint8_t *raw;
    size_t raw_len;
    bool is_raw;
} obis_entry_t;

static tlv_status_t read_value(tlv_cursor_t *cur, obis_entry_t *entry)
{
    tlv_record_t rec;
    tlv_status_t status = tlv_peek_header(cur, &rec);
    if (status != TLV_OK) {
        return status;
    }
    if (rec.type == 1) {
        int64_t value;
        status = tlv_read_int(cur, &value);
        if (status != TLV_OK) {
            return status;
        }
        entry->value = value;
        entry->is_raw = false;
        return TLV_OK;
    }
    if (rec.type == 0) {
        const uint8_t *raw;
        size_t raw_len;
        status = tlv_read_octet(cur, &raw, &raw_len);
        if (status != TLV_OK) {
            return status;
        }
        entry->raw = raw;
        entry->raw_len = raw_len;
        entry->is_raw = true;
        return TLV_OK;
    }
    return TLV_BAD_TYPE;
}

static tlv_status_t parse_entry(tlv_cursor_t *cur, obis_entry_t *entry)
{
    tlv_record_t rec;
    tlv_status_t status = tlv_peek_header(cur, &rec);
    if (status != TLV_OK) {
        return status;
    }
    if (rec.type == 0 && rec.length >= 2 && rec.length <= 5) {
        status = tlv_read_header(cur, &rec);
        if (status != TLV_OK) {
            return status;
        }
    }
    const uint8_t *obis;
    size_t obis_len;
    status = tlv_read_octet(cur, &obis, &obis_len);
    if (status != TLV_OK) {
        return status;
    }
    if (obis_len != 6 || obis[0] > 4) {
        return TLV_BAD_OBIS;
    }
    memcpy(entry->obis, obis, 6);
    entry->scaler = 0;
    entry->unit = 0;
    entry->raw = NULL;
    entry->raw_len = 0;
    entry->is_raw = false;
    for (int i = 0; i < 2; i++) {
        status = tlv_peek_header(cur, &rec);
        if (status != TLV_OK) {
            return status;
        }
        if (rec.type != 1) {
            break;
        }
        int64_t ignored;
        status = tlv_read_int(cur, &ignored);
        if (status != TLV_OK) {
            return status;
        }
    }
    status = tlv_peek_header(cur, &rec);
    if (status != TLV_OK) {
        return status;
    }
    if (rec.type == 0 && rec.length == 3) {
        status = tlv_read_header(cur, &rec);
        if (status != TLV_OK) {
            return status;
        }
        int64_t scaler;
        int64_t unit;
        status = tlv_read_int(cur, &scaler);
        if (status != TLV_OK) {
            return status;
        }
        status = tlv_read_int(cur, &unit);
        if (status != TLV_OK) {
            return status;
        }
        if (scaler < -6 || scaler > 6) {
            return TLV_BAD_LENGTH;
        }
        entry->scaler = (int32_t)scaler;
        entry->unit = (int32_t)unit;
        return read_value(cur, entry);
    }
    return read_value(cur, entry);
}

tlv_status_t tlv_extract_obis(const uint8_t *data, size_t len, tlv_obis_cb_t cb, void *user,
                              tlv_stats_t *stats, size_t *consumed)
{
    tlv_stats_t dummy;
    if (stats == NULL) {
        stats = &dummy;
    }
    if (consumed != NULL) {
        *consumed = 0;
    }
    tlv_cursor_t cur = {.data = data, .len = len, .pos = 0};
    while (cur.pos < cur.len) {
        size_t start = cur.pos;
        tlv_cursor_t attempt = cur;
        obis_entry_t entry;
        tlv_status_t status = parse_entry(&attempt, &entry);
        if (status == TLV_TRUNCATED) {
            stats->truncated++;
            if (consumed != NULL) {
                *consumed = start;
            }
            return TLV_TRUNCATED;
        }
        if (status == TLV_BAD_TYPE) {
            stats->bad_type++;
            cur.pos = start + 1;
            continue;
        }
        if (status == TLV_BAD_LENGTH) {
            stats->bad_length++;
            cur.pos = start + 1;
            continue;
        }
        if (status == TLV_BAD_OBIS) {
            stats->bad_obis++;
            cur.pos = start + 1;
            continue;
        }
        cur = attempt;
        stats->obis_seen++;
        if (cb != NULL) {
            if (entry.is_raw) {
                cb(user, entry.obis, 0, entry.scaler, entry.unit, entry.raw, entry.raw_len);
            } else {
                cb(user, entry.obis, entry.value, entry.scaler, entry.unit, NULL, 0);
            }
        }
    }
    if (consumed != NULL) {
        *consumed = cur.pos;
    }
    return TLV_OK;
}
