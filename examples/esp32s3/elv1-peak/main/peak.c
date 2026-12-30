#include <string.h>

#include "peak.h"

#define OCTET_HEADER 0x02u
#define OCTET_LENGTH 0x06u
#define MAX_FIRST_GROUP 4u
#define TYPE_LIST 0
#define TYPE_INT 1

static bool read_header(const uint8_t *data, size_t len, size_t *pos, uint8_t *type,
                        size_t *length)
{
    if (*pos >= len) {
        return false;
    }
    uint8_t header = data[(*pos)++];
    *type = (uint8_t)(header >> 6);
    *length = (size_t)(header & 0x3Fu);
    if (*length != 0x3Fu) {
        return true;
    }
    size_t extended = 0;
    for (;;) {
        if (*pos >= len || extended > 0xFFFFu) {
            return false;
        }
        uint8_t b = data[(*pos)++];
        extended += (size_t)(b & 0x3Fu);
        if ((b & 0x40u) == 0) {
            break;
        }
    }
    *length = extended;
    return true;
}

static bool read_int(const uint8_t *data, size_t len, size_t *pos, int64_t *out)
{
    uint8_t type;
    size_t length;
    if (!read_header(data, len, pos, &type, &length) || type != TYPE_INT || length < 1 ||
        length > 8 || *pos + length > len) {
        return false;
    }
    uint64_t value = 0;
    uint8_t first = data[*pos];
    for (size_t i = 0; i < length; i++) {
        value = (value << 8) | data[(*pos)++];
    }
    if (length < 8 && (first & 0x80u) != 0) {
        value |= (~0ULL << (length * 8));
    }
    *out = (int64_t)value;
    return true;
}

static bool parse_value(const uint8_t *data, size_t len, size_t pos, int64_t *out)
{
    for (int skip_count = 2; skip_count >= 0; skip_count--) {
        size_t cursor = pos;
        bool ok = true;
        for (int skip = 0; skip < skip_count; skip++) {
            int64_t ignored;
            if (!read_int(data, len, &cursor, &ignored)) {
                ok = false;
                break;
            }
        }
        if (!ok) {
            continue;
        }
        uint8_t type;
        size_t length;
        if (read_header(data, len, &cursor, &type, &length) && type == TYPE_LIST &&
            length == 3) {
            int64_t scaler;
            int64_t unit;
            size_t after_header = cursor;
            if (read_int(data, len, &after_header, &scaler) &&
                read_int(data, len, &after_header, &unit) &&
                read_int(data, len, &after_header, out)) {
                return true;
            }
            continue;
        }
        cursor = pos;
        for (int skip = 0; skip < skip_count; skip++) {
            int64_t ignored;
            if (!read_int(data, len, &cursor, &ignored)) {
                break;
            }
        }
        if (read_int(data, len, &cursor, out)) {
            return true;
        }
    }
    return false;
}

uint32_t epk_scan_values(const uint8_t *payload, size_t len, epk_pair_t *out, uint32_t max_out)
{
    if (payload == NULL || out == NULL || max_out == 0) {
        return 0;
    }
    uint32_t found = 0;
    for (size_t i = 0; i + 8 <= len; i++) {
        if (payload[i] != OCTET_HEADER || payload[i + 1] != OCTET_LENGTH ||
            payload[i + 2] > MAX_FIRST_GROUP) {
            continue;
        }
        int64_t value = 0;
        if (parse_value(payload, len, i + 8, &value)) {
            if (found < max_out) {
                memcpy(out[found].obis, &payload[i + 2], 6);
                out[found].value = value;
                found++;
            }
            i += 7;
        }
    }
    return found;
}

static bool obis_is_blank(const uint8_t obis[6])
{
    for (int i = 0; i < 6; i++) {
        if (obis[i] != 0) {
            return false;
        }
    }
    return true;
}

void epk_init(epk_t *peak, uint32_t capacity)
{
    if (peak == NULL) {
        return;
    }
    memset(peak, 0, sizeof(*peak));
    peak->capacity = capacity > EPK_MAX_OBIS ? EPK_MAX_OBIS : capacity;
    peak->inert = peak->capacity == 0;
}

bool epk_observe(epk_t *peak, int64_t timestamp_us, const uint8_t obis[6], int64_t value)
{
    if (peak == NULL || obis == NULL || peak->inert || timestamp_us < 0) {
        if (peak != NULL) {
            peak->rejected++;
        }
        return false;
    }
    if (obis_is_blank(obis)) {
        peak->bad_obis++;
        return false;
    }
    for (uint32_t i = 0; i < peak->used; i++) {
        epk_entry_t *entry = &peak->entries[i];
        if (memcmp(entry->obis, obis, 6) != 0) {
            continue;
        }
        entry->samples++;
        peak->total_samples++;
        if (value > entry->peak_value) {
            entry->peak_value = value;
            entry->peak_timestamp_us = timestamp_us;
            entry->peak_hits = 1;
        } else if (value == entry->peak_value) {
            entry->peak_hits++;
        }
        return true;
    }
    if (peak->used >= peak->capacity) {
        peak->overflow++;
        return false;
    }
    epk_entry_t *entry = &peak->entries[peak->used++];
    memset(entry, 0, sizeof(*entry));
    memcpy(entry->obis, obis, 6);
    entry->peak_value = value;
    entry->peak_timestamp_us = timestamp_us;
    entry->samples = 1;
    entry->peak_hits = 1;
    peak->total_samples++;
    return true;
}

bool epk_telegram(epk_t *peak, int64_t timestamp_us, const uint8_t *payload, size_t len)
{
    if (peak == NULL || peak->inert || timestamp_us < 0 || (payload == NULL && len > 0)) {
        if (peak != NULL) {
            peak->rejected++;
        }
        return false;
    }
    epk_pair_t pairs[16];
    uint32_t pairs_found = epk_scan_values(payload, len, pairs, 16);
    peak->total_telegrams++;
    peak->total_bytes += (uint32_t)len;
    for (uint32_t i = 0; i < pairs_found; i++) {
        (void)epk_observe(peak, timestamp_us, pairs[i].obis, pairs[i].value);
    }
    return true;
}

void epk_snapshot(const epk_t *peak, epk_snapshot_t *snapshot)
{
    if (peak == NULL || snapshot == NULL) {
        return;
    }
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->capacity = peak->capacity;
    snapshot->used = peak->used;
    snapshot->total_telegrams = peak->total_telegrams;
    snapshot->total_bytes = peak->total_bytes;
    snapshot->total_samples = peak->total_samples;
    snapshot->rejected = peak->rejected;
    snapshot->bad_obis = peak->bad_obis;
    snapshot->overflow = peak->overflow;
    for (uint32_t i = 0; i < peak->used; i++) {
        snapshot->entries[i] = peak->entries[i];
    }
}
