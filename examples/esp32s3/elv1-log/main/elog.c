#include <string.h>

#include "elog.h"

#define OBIS_OCTET_HEADER 0x02u
#define OBIS_OCTET_LENGTH 0x06u
#define OBIS_MAX_FIRST_GROUP 4u

uint32_t elog_scan_obis(const uint8_t *payload, size_t len, uint8_t first_obis[6])
{
    if (payload == NULL) {
        return 0;
    }
    uint32_t found = 0;
    for (size_t i = 0; i + 8 <= len; i++) {
        if (payload[i] != OBIS_OCTET_HEADER || payload[i + 1] != OBIS_OCTET_LENGTH) {
            continue;
        }
        if (payload[i + 2] > OBIS_MAX_FIRST_GROUP) {
            continue;
        }
        if (found == 0 && first_obis != NULL) {
            memcpy(first_obis, &payload[i + 2], 6);
        }
        found++;
        i += 7;
    }
    return found;
}

void elog_init(elog_t *logger, uint32_t capacity)
{
    if (logger == NULL) {
        return;
    }
    memset(logger, 0, sizeof(*logger));
    logger->capacity = capacity > ELOG_MAX_CAPACITY ? ELOG_MAX_CAPACITY : capacity;
    logger->inert = logger->capacity == 0;
}

bool elog_append(elog_t *logger, int64_t timestamp_us, const uint8_t *payload, size_t len)
{
    if (logger == NULL) {
        return false;
    }
    if (logger->inert || timestamp_us < 0 || (payload == NULL && len > 0)) {
        logger->rejected++;
        return false;
    }
    uint8_t obis[6];
    uint32_t obis_count = elog_scan_obis(payload, len, obis);
    elog_entry_t *slot = &logger->entries[logger->write_pos];
    slot->seq = logger->total + 1;
    slot->timestamp_us = timestamp_us;
    slot->byte_len = (uint32_t)len;
    slot->has_obis = obis_count > 0;
    slot->obis_count = obis_count;
    if (obis_count > 0) {
        memcpy(slot->obis, obis, 6);
    } else {
        memset(slot->obis, 0, sizeof(slot->obis));
    }
    logger->write_pos = (logger->write_pos + 1) % logger->capacity;
    if (logger->count == logger->capacity) {
        logger->overwritten++;
    } else {
        logger->count++;
    }
    logger->total++;
    logger->obis_seen += obis_count;
    return true;
}

void elog_snapshot(const elog_t *logger, elog_snapshot_t *snapshot)
{
    if (logger == NULL || snapshot == NULL) {
        return;
    }
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->total = logger->total;
    snapshot->stored = logger->count;
    snapshot->overwritten = logger->overwritten;
    snapshot->rejected = logger->rejected;
    snapshot->obis_seen = logger->obis_seen;
    if (logger->count > 0) {
        uint32_t latest = (logger->write_pos + logger->capacity - 1) % logger->capacity;
        snapshot->last_seq = logger->entries[latest].seq;
        snapshot->last_timestamp_us = logger->entries[latest].timestamp_us;
        snapshot->has_last = true;
    }
}

bool elog_get_latest(const elog_t *logger, uint32_t index_from_latest, elog_entry_t *out)
{
    if (logger == NULL || out == NULL || index_from_latest >= logger->count) {
        return false;
    }
    uint32_t index = (logger->write_pos + logger->capacity - 1 - index_from_latest) %
                     logger->capacity;
    *out = logger->entries[index];
    return true;
}
