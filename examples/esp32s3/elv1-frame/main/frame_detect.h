#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t frames_ok;
    uint32_t frames_bad;
    uint32_t missing_end;
    uint32_t empty_frames;
    uint32_t overlong;
    uint32_t garbage_bytes;
    uint32_t bytes_seen;
} frame_detect_stats_t;

typedef struct {
    uint32_t length;
    bool ok;
} frame_detect_result_t;

typedef void (*frame_detect_cb_t)(void *user, const frame_detect_result_t *result);

typedef enum {
    FRAME_WAIT_START = 0,
    FRAME_IN_FRAME,
} frame_detect_state_t;

typedef struct {
    frame_detect_state_t state;
    uint32_t max_len;
    frame_detect_cb_t cb;
    void *user;
    frame_detect_stats_t stats;
    uint32_t payload_len;
    uint32_t run;
} frame_detect_t;

void frame_detect_init(frame_detect_t *detector, uint32_t max_len, frame_detect_cb_t cb, void *user);
void frame_detect_feed(frame_detect_t *detector, uint8_t byte);
const frame_detect_stats_t *frame_detect_stats(const frame_detect_t *detector);
