#pragma once

#include <stdint.h>

typedef struct {
    int sck, mosi, miso, cs, reset, busy, dio1;
    int freq_mhz;
} sx1262_cfg_t;

typedef struct {
    uint8_t version;
} sx1262_t;

int sx1262_init(sx1262_t *dev, const sx1262_cfg_t *cfg);
int sx1262_tx(sx1262_t *dev, const uint8_t *data, uint8_t len);
