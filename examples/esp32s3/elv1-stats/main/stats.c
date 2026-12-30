#include <string.h>

#include "stats.h"

#define OBIS_OCTET_HEADER 0x02u
#define OBIS_OCTET_LENGTH 0x06u
#define OBIS_MAX_FIRST_GROUP 4u
#define TLV_LIST 0
#define TLV_INT 1

static bool read_tlv_header(const uint8_t *data, size_t len, size_t *pos, uint8_t *type,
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
        if (*pos >= len) {
            return false;
        }
        uint8_t b = data[(*pos)++];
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

static bool read_int_at(const uint8_t *data, size_t len, size_t *pos, int64_t *out)
{
    uint8_t type;
    size_t length;
    if (!read_tlv_header(data, len, pos, &type, &length) || type != TLV_INT || length < 1 ||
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

static bool peek_tlv_header(const uint8_t *data, size_t len, size_t pos, uint8_t *type,
                            size_t *length)
{
    return read_tlv_header(data, len, &pos, type, length);
}

uint32_t estats_scan_values(const uint8_t *payload, size_t len, estats_pair_t *out,
                            uint32_t max_out)
{
    if (payload == NULL) {
        return 0;
    }
    uint32_t found = 0;
    for (size_t i = 0; i + 8 <= len; i++) {
        if (payload[i] != OBIS_OCTET_HEADER || payload[i + 1] != OBIS_OCTET_LENGTH ||
            payload[i + 2] > OBIS_MAX_FIRST_GROUP) {
            continue;
        }
        int64_t value = 0;
        bool ok = false;
        for (int skip_count = 2; skip_count >= 0 && !ok; skip_count--) {
            size_t pos = i + 8;
            bool skips_ok = true;
            for (int skip = 0; skip < skip_count; skip++) {
                int64_t ignored;
                if (!read_int_at(payload, len, &pos, &ignored)) {
                    skips_ok = false;
                    break;
                }
            }
            if (!skips_ok) {
                continue;
            }
            uint8_t type;
            size_t length;
            if (peek_tlv_header(payload, len, pos, &type, &length) && type == TLV_LIST &&
                length == 3) {
                int64_t scaler;
                int64_t unit;
                ok = read_tlv_header(payload, len, &pos, &type, &length) &&
                     read_int_at(payload, len, &pos, &scaler) &&
                     read_int_at(payload, len, &pos, &unit) &&
                     read_int_at(payload, len, &pos, &value);
            } else {
                ok = read_int_at(payload, len, &pos, &value);
            }
        }
        if (ok && found < max_out && out != NULL) {
            memcpy(out[found].obis, &payload[i + 2], 6);
            out[found].value = value;
        }
        if (ok) {
            found++;
        }
        i += 7;
    }
    return found;
}

void estats_init(estats_t *stats, uint32_t capacity)
{
    if (stats == NULL) {
        return;
    }
    memset(stats, 0, sizeof(*stats));
    stats->capacity = capacity > ESTATS_MAX_OBIS ? ESTATS_MAX_OBIS : capacity;
    stats->inert = stats->capacity == 0;
}

bool estats_observe(estats_t *stats, const uint8_t obis[6], int64_t value)
{
    if (stats == NULL || obis == NULL || stats->inert) {
        return false;
    }
    for (uint32_t i = 0; i < stats->used; i++) {
        if (memcmp(stats->entries[i].obis, obis, 6) == 0) {
            estats_obis_t *entry = &stats->entries[i];
            entry->count++;
            entry->sum += value;
            if (!entry->has_value || value < entry->min) {
                entry->min = value;
            }
            if (!entry->has_value || value > entry->max) {
                entry->max = value;
            }
            entry->has_value = true;
            stats->window_obis++;
            stats->total_obis++;
            return true;
        }
    }
    if (stats->used >= stats->capacity) {
        stats->window_overflow++;
        stats->total_overflow++;
        return false;
    }
    estats_obis_t *entry = &stats->entries[stats->used++];
    memset(entry, 0, sizeof(*entry));
    memcpy(entry->obis, obis, 6);
    entry->count = 1;
    entry->sum = value;
    entry->min = value;
    entry->max = value;
    entry->has_value = true;
    stats->window_obis++;
    stats->total_obis++;
    return true;
}

bool estats_telegram(estats_t *stats, int64_t timestamp_us, const uint8_t *payload, size_t len)
{
    if (stats == NULL || stats->inert || timestamp_us < 0 || (payload == NULL && len > 0)) {
        if (stats != NULL) {
            stats->window_rejected++;
            stats->total_rejected++;
        }
        return false;
    }
    estats_pair_t pairs[16];
    uint32_t pairs_found = estats_scan_values(payload, len, pairs, 16);
    stats->window_telegrams++;
    stats->total_telegrams++;
    stats->window_bytes += (uint32_t)len;
    stats->total_bytes += (uint32_t)len;
    for (uint32_t i = 0; i < pairs_found; i++) {
        (void)estats_observe(stats, pairs[i].obis, pairs[i].value);
    }
    return true;
}

void estats_snapshot(const estats_t *stats, estats_snapshot_t *snapshot)
{
    if (stats == NULL || snapshot == NULL) {
        return;
    }
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->window_telegrams = stats->window_telegrams;
    snapshot->window_bytes = stats->window_bytes;
    snapshot->window_obis = stats->window_obis;
    snapshot->window_rejected = stats->window_rejected;
    snapshot->window_overflow = stats->window_overflow;
    snapshot->total_telegrams = stats->total_telegrams;
    snapshot->total_bytes = stats->total_bytes;
    snapshot->total_obis = stats->total_obis;
    snapshot->total_rejected = stats->total_rejected;
    snapshot->total_overflow = stats->total_overflow;
    snapshot->used = stats->used;
    memcpy(snapshot->entries, stats->entries, sizeof(snapshot->entries));
}

void estats_reset_window(estats_t *stats)
{
    if (stats == NULL) {
        return;
    }
    memset(stats->entries, 0, sizeof(stats->entries));
    stats->used = 0;
    stats->window_telegrams = 0;
    stats->window_bytes = 0;
    stats->window_obis = 0;
    stats->window_rejected = 0;
    stats->window_overflow = 0;
}
