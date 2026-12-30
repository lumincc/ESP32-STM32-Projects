#include <string.h>

#include "crc_check.h"

uint16_t crc16_ccitt_update(uint16_t crc, uint8_t byte)
{
    crc ^= (uint16_t)byte << 8;
    for (int i = 0; i < 8; i++) {
        if (crc & 0x8000) {
            crc = (uint16_t)((crc << 1) ^ 0x1021);
        } else {
            crc = (uint16_t)(crc << 1);
        }
    }
    return crc;
}

uint16_t crc16_ccitt(const uint8_t *data, size_t len)
{
    uint16_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc = crc16_ccitt_update(crc, data[i]);
    }
    return crc;
}

void crc_check_init(crc_check_t *checker, uint32_t max_len, crc_frame_cb_t cb, void *user)
{
    memset(checker, 0, sizeof(*checker));
    checker->state = CRC_WAIT_START;
    checker->max_len = max_len;
    checker->cb = cb;
    checker->user = user;
}

const crc_check_stats_t *crc_check_stats(const crc_check_t *checker)
{
    return &checker->stats;
}

static void fail(crc_check_t *checker, uint8_t byte, uint32_t *counter)
{
    checker->stats.frames_bad++;
    (*counter)++;
    checker->state = CRC_WAIT_START;
    checker->length_count = 0;
    checker->length_acc = 0;
    checker->payload_idx = 0;
    checker->crc_count = 0;
    checker->run = byte == 0x1B ? 1 : 0;
    checker->crc = 0;
}

static void process_length(crc_check_t *checker, uint8_t byte)
{
    checker->crc = crc16_ccitt_update(checker->crc, byte);
    checker->length_acc |= (uint32_t)byte << (8 * checker->length_count);
    checker->length_count++;
    if (checker->length_count != 4) {
        return;
    }
    checker->declared_len = checker->length_acc;
    if (checker->declared_len < 6 || checker->declared_len > checker->max_len + 6) {
        fail(checker, byte, &checker->stats.bad_length);
        return;
    }
    checker->state = CRC_PAYLOAD;
    checker->payload_len = checker->declared_len - 2;
    checker->payload_idx = 0;
}

void crc_check_feed(crc_check_t *checker, uint8_t byte)
{
    switch (checker->state) {
    case CRC_WAIT_START:
        if (byte == 0x1B) {
            checker->run++;
            return;
        }
        if (checker->run < 4) {
            checker->run = 0;
            return;
        }
        checker->run = 0;
        checker->crc = 0;
        for (int i = 0; i < 4; i++) {
            checker->crc = crc16_ccitt_update(checker->crc, 0x1B);
        }
        checker->state = CRC_LENGTH;
        checker->length_count = 0;
        checker->length_acc = 0;
        process_length(checker, byte);
        return;

    case CRC_LENGTH:
        process_length(checker, byte);
        return;

    case CRC_PAYLOAD:
        checker->crc = crc16_ccitt_update(checker->crc, byte);
        if (checker->payload_idx <= 1) {
            if (byte != 0x01) {
                fail(checker, byte, &checker->stats.bad_framing);
                return;
            }
        } else if (checker->payload_idx == 2) {
            if (byte != 0x76) {
                fail(checker, byte, &checker->stats.bad_framing);
                return;
            }
        } else if (checker->payload_idx == checker->payload_len - 1) {
            if (byte != 0x0A) {
                fail(checker, byte, &checker->stats.bad_framing);
                return;
            }
        }
        checker->payload_idx++;
        if (checker->payload_idx == checker->payload_len) {
            checker->state = CRC_FIELD;
            checker->crc_count = 0;
            checker->expected_crc = 0;
        }
        return;

    case CRC_FIELD:
        if (checker->crc_count == 0) {
            checker->expected_crc = byte;
        } else {
            checker->expected_crc |= (uint16_t)byte << 8;
        }
        checker->crc_count++;
        if (checker->crc_count == 2) {
            checker->state = CRC_END_SEQ;
            checker->run = 0;
        }
        return;

    case CRC_END_SEQ:
        if (byte != 0x1B) {
            fail(checker, byte, &checker->stats.bad_framing);
            return;
        }
        checker->run++;
        if (checker->run == 4) {
            crc_frame_result_t result = {
                .declared_len = checker->declared_len,
                .computed_crc = checker->crc,
                .expected_crc = checker->expected_crc,
                .ok = checker->crc == checker->expected_crc,
            };
            if (result.ok) {
                checker->stats.frames_ok++;
            } else {
                checker->stats.frames_bad++;
                checker->stats.crc_fail++;
            }
            if (checker->cb != NULL) {
                checker->cb(checker->user, &result);
            }
            checker->state = CRC_WAIT_START;
            checker->run = 0;
            checker->crc = 0;
        }
        return;
    }
}
