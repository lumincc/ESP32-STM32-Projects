#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *data;
    size_t len;
    size_t pos;
} tlv_cursor_t;

typedef struct {
    uint8_t type;
    size_t length;
    const uint8_t *payload;
    size_t header_len;
} tlv_record_t;

typedef enum {
    TLV_OK = 0,
    TLV_TRUNCATED,
    TLV_BAD_TYPE,
    TLV_BAD_LENGTH,
    TLV_BAD_OBIS,
} tlv_status_t;

typedef struct {
    uint32_t records_seen;
    uint32_t obis_seen;
    uint32_t bad_type;
    uint32_t truncated;
    uint32_t bad_length;
    uint32_t bad_obis;
} tlv_stats_t;

typedef void (*tlv_record_cb_t)(void *user, const tlv_record_t *record);

typedef void (*tlv_obis_cb_t)(void *user, const uint8_t obis[6], int64_t value, int32_t scaler,
                              int32_t unit, const uint8_t *raw, size_t raw_len);

tlv_status_t tlv_walk_buffer(const uint8_t *data, size_t len, tlv_record_cb_t cb, void *user,
                             tlv_stats_t *stats, size_t *consumed);

tlv_status_t tlv_extract_obis(const uint8_t *data, size_t len, tlv_obis_cb_t cb, void *user,
                              tlv_stats_t *stats, size_t *consumed);
