#include <string.h>

#include "avg.h"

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

uint32_t eavg_scan_values(const uint8_t *payload, size_t len, eavg_pair_t *out,
                          uint32_t max_out)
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

static void push_sample(eavg_entry_t *entry, uint32_t window, int64_t value)
{
    if (entry->count < window) {
        entry->values[entry->head] = value;
        entry->count++;
    } else {
        entry->sum -= entry->values[entry->head];
        entry->values[entry->head] = value;
    }
    entry->head = (entry->head + 1u) % window;
    entry->sum += value;
    entry->total++;
}

void eavg_init(eavg_t *avg, uint32_t capacity, uint32_t window)
{
    if (avg == NULL) {
        return;
    }
    memset(avg, 0, sizeof(*avg));
    avg->capacity = capacity > EAVG_MAX_OBIS ? EAVG_MAX_OBIS : capacity;
    avg->window = window > EAVG_MAX_WINDOW ? EAVG_MAX_WINDOW : window;
    avg->inert = avg->capacity == 0 || avg->window == 0;
}

bool eavg_observe(eavg_t *avg, const uint8_t obis[6], int64_t value)
{
    if (avg == NULL || obis == NULL || avg->inert) {
        return false;
    }
    for (uint32_t i = 0; i < avg->used; i++) {
        if (memcmp(avg->entries[i].obis, obis, 6) == 0) {
            push_sample(&avg->entries[i], avg->window, value);
            avg->total_samples++;
            return true;
        }
    }
    if (avg->used >= avg->capacity) {
        avg->overflow++;
        return false;
    }
    eavg_entry_t *entry = &avg->entries[avg->used++];
    memset(entry, 0, sizeof(*entry));
    memcpy(entry->obis, obis, 6);
    push_sample(entry, avg->window, value);
    avg->total_samples++;
    return true;
}

bool eavg_telegram(eavg_t *avg, int64_t timestamp_us, const uint8_t *payload, size_t len)
{
    if (avg == NULL || avg->inert || timestamp_us < 0 || (payload == NULL && len > 0)) {
        if (avg != NULL) {
            avg->rejected++;
        }
        return false;
    }
    eavg_pair_t pairs[16];
    uint32_t pairs_found = eavg_scan_values(payload, len, pairs, 16);
    avg->total_telegrams++;
    avg->total_bytes += (uint32_t)len;
    for (uint32_t i = 0; i < pairs_found; i++) {
        (void)eavg_observe(avg, pairs[i].obis, pairs[i].value);
    }
    return true;
}

void eavg_snapshot(const eavg_t *avg, eavg_snapshot_t *snapshot)
{
    if (avg == NULL || snapshot == NULL) {
        return;
    }
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->window = avg->window;
    snapshot->capacity = avg->capacity;
    snapshot->used = avg->used;
    snapshot->total_telegrams = avg->total_telegrams;
    snapshot->total_bytes = avg->total_bytes;
    snapshot->total_samples = avg->total_samples;
    snapshot->rejected = avg->rejected;
    snapshot->overflow = avg->overflow;
    for (uint32_t i = 0; i < avg->used; i++) {
        eavg_snapshot_entry_t *entry = &snapshot->entries[i];
        const eavg_entry_t *source = &avg->entries[i];
        memcpy(entry->obis, source->obis, 6);
        entry->count = source->count;
        entry->total = source->total;
        entry->sum = source->sum;
        entry->full = source->count == avg->window;
        if (source->count > 0) {
            entry->mean = source->sum / (int64_t)source->count;
            entry->mean_milli = entry->mean * 1000 +
                                ((source->sum % (int64_t)source->count) * 1000) /
                                    (int64_t)source->count;
        }
    }
}
