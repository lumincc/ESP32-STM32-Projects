#include <string.h>

#include "frame_detect.h"

#define MARKER_BYTE 0x1Bu
#define MARKER_RUN 4u
#define START_BYTE 0x01u
#define END_BYTE 0x1Au

void frame_detect_init(frame_detect_t *detector, uint32_t max_len, frame_detect_cb_t cb, void *user)
{
    memset(detector, 0, sizeof(*detector));
    detector->state = FRAME_WAIT_START;
    detector->max_len = max_len;
    detector->cb = cb;
    detector->user = user;
}

const frame_detect_stats_t *frame_detect_stats(const frame_detect_t *detector)
{
    return &detector->stats;
}

static void finish_frame(frame_detect_t *detector)
{
    frame_detect_result_t result = {
        .length = detector->payload_len,
        .ok = detector->payload_len > 0,
    };
    if (result.ok) {
        detector->stats.frames_ok++;
    } else {
        detector->stats.frames_bad++;
        detector->stats.empty_frames++;
    }
    if (detector->cb != NULL) {
        detector->cb(detector->user, &result);
    }
    detector->state = FRAME_WAIT_START;
    detector->payload_len = 0;
    detector->run = 0;
}

void frame_detect_feed(frame_detect_t *detector, uint8_t byte)
{
    detector->stats.bytes_seen++;
    if (detector->state == FRAME_WAIT_START) {
        if (byte == MARKER_BYTE) {
            detector->run++;
            return;
        }
        if (detector->run >= MARKER_RUN && byte == START_BYTE) {
            detector->state = FRAME_IN_FRAME;
            detector->payload_len = 0;
            detector->run = 0;
            return;
        }
        detector->stats.garbage_bytes += detector->run + 1;
        detector->run = 0;
        return;
    }
    if (byte == MARKER_BYTE) {
        detector->run++;
        return;
    }
    if (detector->run >= MARKER_RUN && byte == END_BYTE) {
        finish_frame(detector);
        return;
    }
    if (detector->run >= MARKER_RUN && byte == START_BYTE) {
        detector->stats.frames_bad++;
        detector->stats.missing_end++;
        detector->payload_len = 0;
        detector->run = 0;
        return;
    }
    detector->payload_len += detector->run + 1;
    detector->run = 0;
    if (detector->payload_len > detector->max_len) {
        detector->stats.frames_bad++;
        detector->stats.overlong++;
        detector->state = FRAME_WAIT_START;
        detector->payload_len = 0;
    }
}
