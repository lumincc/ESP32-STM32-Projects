#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t frames_ok;
    uint32_t frames_bad;
    uint32_t crc_fail;
    uint32_t decode_fail;
    uint32_t obis_seen;
} sml_stats_t;

typedef void (*sml_obis_cb_t)(void *user, const uint8_t obis[6], int64_t value, int32_t scaler,
                              int32_t unit, const uint8_t *raw, size_t raw_len);

typedef enum {
    SML_WAIT_START,
    SML_LENGTH,
    SML_DIVISOR,
    SML_START_BYTE,
    SML_BODY,
    SML_END_BYTE,
    SML_CRC,
    SML_END_SEQ,
} sml_state_t;

typedef struct {
    sml_state_t state;
    uint8_t start_run;
    uint8_t len_buf[4];
    size_t len_idx;
    uint8_t divisor_buf[2];
    size_t divisor_idx;
    uint32_t declared_len;
    size_t body_expected;
    uint8_t *body;
    size_t body_cap;
    size_t body_len;
    uint8_t crc_buf[2];
    size_t crc_idx;
    uint16_t crc;
    uint8_t end_seq_count;
    sml_obis_cb_t obis_cb;
    void *obis_user;
    sml_stats_t stats;
} sml_decoder_t;

uint16_t sml_crc16_update(uint16_t crc, uint8_t byte);

void sml_decoder_init(sml_decoder_t *decoder, uint8_t *body_buf, size_t body_cap, sml_obis_cb_t cb,
                      void *user);

void sml_decoder_feed(sml_decoder_t *decoder, uint8_t byte);

const sml_stats_t *sml_decoder_stats(const sml_decoder_t *decoder);
