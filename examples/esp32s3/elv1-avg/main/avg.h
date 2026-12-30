#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define EAVG_MAX_OBIS 16u
#define EAVG_MAX_WINDOW 32u

typedef struct {
    uint8_t obis[6];
    int64_t value;
} eavg_pair_t;

typedef struct {
    uint8_t obis[6];
    int64_t values[EAVG_MAX_WINDOW];
    uint32_t head;
    uint32_t count;
    uint32_t total;
    int64_t sum;
} eavg_entry_t;

typedef struct {
    eavg_entry_t entries[EAVG_MAX_OBIS];
    uint32_t capacity;
    uint32_t window;
    uint32_t used;
    uint32_t total_telegrams;
    uint32_t total_bytes;
    uint32_t total_samples;
    uint32_t rejected;
    uint32_t overflow;
    bool inert;
} eavg_t;

typedef struct {
    uint8_t obis[6];
    uint32_t count;
    uint32_t total;
    int64_t sum;
    int64_t mean;
    int64_t mean_milli;
    bool full;
} eavg_snapshot_entry_t;

typedef struct {
    uint32_t window;
    uint32_t capacity;
    uint32_t used;
    uint32_t total_telegrams;
    uint32_t total_bytes;
    uint32_t total_samples;
    uint32_t rejected;
    uint32_t overflow;
    eavg_snapshot_entry_t entries[EAVG_MAX_OBIS];
} eavg_snapshot_t;

void eavg_init(eavg_t *avg, uint32_t capacity, uint32_t window);
bool eavg_observe(eavg_t *avg, const uint8_t obis[6], int64_t value);
bool eavg_telegram(eavg_t *avg, int64_t timestamp_us, const uint8_t *payload, size_t len);
void eavg_snapshot(const eavg_t *avg, eavg_snapshot_t *snapshot);
uint32_t eavg_scan_values(const uint8_t *payload, size_t len, eavg_pair_t *out,
                          uint32_t max_out);
