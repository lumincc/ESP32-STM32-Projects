#pragma once

#include <stdbool.h>
#include <stdint.h>

#define RATE_LIMITER_MAX_HISTORY 1024u

typedef struct {
    int64_t timestamps[RATE_LIMITER_MAX_HISTORY];
    uint32_t count;
    uint32_t window_us;
    uint32_t max_per_window;
    uint32_t history_cap;
    uint32_t total_seen;
    uint32_t accepted;
    uint32_t dropped;
    bool inert;
} rate_limiter_t;

typedef struct {
    uint32_t in_window;
    double rate_per_s;
    uint32_t accepted;
    uint32_t dropped;
    uint32_t total_seen;
} rate_limiter_snapshot_t;

void rate_limiter_init(rate_limiter_t *limiter, uint32_t window_us, uint32_t max_per_window,
                       uint32_t history_cap);
bool rate_limiter_record(rate_limiter_t *limiter, int64_t now_us);
void rate_limiter_snapshot(const rate_limiter_t *limiter, int64_t now_us,
                           rate_limiter_snapshot_t *snapshot);
