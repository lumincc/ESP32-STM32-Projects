#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t frames_ok;
    uint32_t frames_bad;
    uint32_t crc_fail;
    uint32_t bad_length;
    uint32_t bad_framing;
} crc_check_stats_t;

typedef struct {
    uint32_t declared_len;
    uint16_t computed_crc;
    uint16_t expected_crc;
    bool ok;
} crc_frame_result_t;

typedef void (*crc_frame_cb_t)(void *user, const crc_frame_result_t *result);

typedef enum {
    CRC_WAIT_START = 0,
    CRC_LENGTH,
    CRC_PAYLOAD,
    CRC_FIELD,
    CRC_END_SEQ,
} crc_check_state_t;

typedef struct {
    crc_check_state_t state;
    uint32_t max_len;
    crc_frame_cb_t cb;
    void *user;
    crc_check_stats_t stats;
    uint16_t crc;
    uint32_t declared_len;
    uint32_t length_acc;
    uint8_t length_count;
    uint32_t payload_len;
    uint32_t payload_idx;
    uint16_t expected_crc;
    uint8_t crc_count;
    uint8_t run;
} crc_check_t;

uint16_t crc16_ccitt_update(uint16_t crc, uint8_t byte);
uint16_t crc16_ccitt(const uint8_t *data, size_t len);
void crc_check_init(crc_check_t *checker, uint32_t max_len, crc_frame_cb_t cb, void *user);
void crc_check_feed(crc_check_t *checker, uint8_t byte);
const crc_check_stats_t *crc_check_stats(const crc_check_t *checker);
