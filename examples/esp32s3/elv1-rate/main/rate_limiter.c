#include <string.h>

#include "rate_limiter.h"

static int64_t window_cutoff(int64_t now_us, uint32_t window_us)
{
    if (now_us < INT64_MIN + (int64_t)window_us) {
        return INT64_MIN;
    }
    return now_us - (int64_t)window_us;
}

void rate_limiter_init(rate_limiter_t *limiter, uint32_t window_us, uint32_t max_per_window,
                       uint32_t history_cap)
{
    if (limiter == NULL) {
        return;
    }
    memset(limiter, 0, sizeof(*limiter));
    limiter->window_us = window_us;
    limiter->max_per_window = max_per_window;
    limiter->history_cap = history_cap > RATE_LIMITER_MAX_HISTORY ? RATE_LIMITER_MAX_HISTORY
                                                                  : history_cap;
    limiter->inert = window_us == 0 || max_per_window == 0 || history_cap == 0;
}

bool rate_limiter_record(rate_limiter_t *limiter, int64_t now_us)
{
    if (limiter == NULL) {
        return false;
    }
    limiter->total_seen++;
    if (limiter->inert) {
        limiter->dropped++;
        return false;
    }
    int64_t cutoff = window_cutoff(now_us, limiter->window_us);
    uint32_t write = 0;
    uint32_t in_window = 0;
    for (uint32_t read = 0; read < limiter->count; read++) {
        int64_t ts = limiter->timestamps[read];
        if (ts <= cutoff) {
            continue;
        }
        limiter->timestamps[write++] = ts;
        if (ts <= now_us) {
            in_window++;
        }
    }
    limiter->count = write;
    if (in_window >= limiter->max_per_window) {
        limiter->dropped++;
        return false;
    }
    if (limiter->count == limiter->history_cap) {
        memmove(&limiter->timestamps[0], &limiter->timestamps[1],
                (limiter->count - 1) * sizeof(limiter->timestamps[0]));
        limiter->count--;
    }
    limiter->timestamps[limiter->count++] = now_us;
    limiter->accepted++;
    return true;
}

void rate_limiter_snapshot(const rate_limiter_t *limiter, int64_t now_us,
                           rate_limiter_snapshot_t *snapshot)
{
    if (limiter == NULL || snapshot == NULL) {
        return;
    }
    snapshot->accepted = limiter->accepted;
    snapshot->dropped = limiter->dropped;
    snapshot->total_seen = limiter->total_seen;
    if (limiter->inert || limiter->window_us == 0) {
        snapshot->in_window = 0;
        snapshot->rate_per_s = 0.0;
        return;
    }
    int64_t cutoff = window_cutoff(now_us, limiter->window_us);
    uint32_t in_window = 0;
    for (uint32_t i = 0; i < limiter->count; i++) {
        int64_t ts = limiter->timestamps[i];
        if (ts > cutoff && ts <= now_us) {
            in_window++;
        }
    }
    snapshot->in_window = in_window;
    snapshot->rate_per_s = (double)in_window * 1e6 / (double)limiter->window_us;
}
