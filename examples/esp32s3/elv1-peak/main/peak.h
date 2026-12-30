#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define EPK_MAX_OBIS 16u

typedef struct {
    uint8_t obis[6];
    int64_t value;
} epk_pair_t;

typedef struct {
    uint8_t obis[6];
    int64_t peak_value;
    int64_t peak_timestamp_us;
    uint32_t samples;
    uint32_t peak_hits;
} epk_entry_t;

typedef struct {
    epk_entry_t entries[EPK_MAX_OBIS];
    uint32_t capacity;
    uint32_t used;
    uint32_t total_telegrams;
    uint32_t total_bytes;
    uint32_t total_samples;
    uint32_t rejected;
    uint32_t bad_obis;
    uint32_t overflow;
    bool inert;
} epk_t;

typedef struct {
    uint32_t capacity;
    uint32_t used;
    uint32_t total_telegrams;
    uint32_t total_bytes;
    uint32_t total_samples;
    uint32_t rejected;
    uint32_t bad_obis;
    uint32_t overflow;
    epk_entry_t entries[EPK_MAX_OBIS];
} epk_snapshot_t;

void epk_init(epk_t *peak, uint32_t capacity);
bool epk_observe(epk_t *peak, int64_t timestamp_us, const uint8_t obis[6], int64_t value);
bool epk_telegram(epk_t *peak, int64_t timestamp_us, const uint8_t *payload, size_t len);
void epk_snapshot(const epk_t *peak, epk_snapshot_t *snapshot);
uint32_t epk_scan_values(const uint8_t *payload, size_t len, epk_pair_t *out, uint32_t max_out);
