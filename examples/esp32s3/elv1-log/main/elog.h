#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ELOG_MAX_CAPACITY 256u

typedef struct {
    uint32_t seq;
    int64_t timestamp_us;
    uint32_t byte_len;
    uint8_t obis[6];
    bool has_obis;
    uint32_t obis_count;
} elog_entry_t;

typedef struct {
    elog_entry_t entries[ELOG_MAX_CAPACITY];
    uint32_t capacity;
    uint32_t write_pos;
    uint32_t count;
    uint32_t total;
    uint32_t overwritten;
    uint32_t rejected;
    uint32_t obis_seen;
    bool inert;
} elog_t;

typedef struct {
    uint32_t total;
    uint32_t stored;
    uint32_t overwritten;
    uint32_t rejected;
    uint32_t obis_seen;
    uint32_t last_seq;
    int64_t last_timestamp_us;
    bool has_last;
} elog_snapshot_t;

void elog_init(elog_t *logger, uint32_t capacity);
bool elog_append(elog_t *logger, int64_t timestamp_us, const uint8_t *payload, size_t len);
void elog_snapshot(const elog_t *logger, elog_snapshot_t *snapshot);
bool elog_get_latest(const elog_t *logger, uint32_t index_from_latest, elog_entry_t *out);
uint32_t elog_scan_obis(const uint8_t *payload, size_t len, uint8_t first_obis[6]);
