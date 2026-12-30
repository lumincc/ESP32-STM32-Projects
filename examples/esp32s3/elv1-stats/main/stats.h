#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ESTATS_MAX_OBIS 32u

typedef struct {
    uint8_t obis[6];
    int64_t value;
} estats_pair_t;

typedef struct {
    uint8_t obis[6];
    uint32_t count;
    int64_t sum;
    int64_t min;
    int64_t max;
    bool has_value;
} estats_obis_t;

typedef struct {
    estats_obis_t entries[ESTATS_MAX_OBIS];
    uint32_t capacity;
    uint32_t used;
    uint32_t window_telegrams;
    uint32_t window_bytes;
    uint32_t window_obis;
    uint32_t window_rejected;
    uint32_t window_overflow;
    uint32_t total_telegrams;
    uint32_t total_bytes;
    uint32_t total_obis;
    uint32_t total_rejected;
    uint32_t total_overflow;
    bool inert;
} estats_t;

typedef struct {
    uint32_t window_telegrams;
    uint32_t window_bytes;
    uint32_t window_obis;
    uint32_t window_rejected;
    uint32_t window_overflow;
    uint32_t total_telegrams;
    uint32_t total_bytes;
    uint32_t total_obis;
    uint32_t total_rejected;
    uint32_t total_overflow;
    uint32_t used;
    estats_obis_t entries[ESTATS_MAX_OBIS];
} estats_snapshot_t;

void estats_init(estats_t *stats, uint32_t capacity);
bool estats_observe(estats_t *stats, const uint8_t obis[6], int64_t value);
bool estats_telegram(estats_t *stats, int64_t timestamp_us, const uint8_t *payload, size_t len);
void estats_snapshot(const estats_t *stats, estats_snapshot_t *snapshot);
void estats_reset_window(estats_t *stats);
uint32_t estats_scan_values(const uint8_t *payload, size_t len, estats_pair_t *out,
                            uint32_t max_out);
