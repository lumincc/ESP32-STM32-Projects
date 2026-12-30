#ifndef OBIS_H
#define OBIS_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t a;
    uint8_t b;
    uint8_t c;
    uint8_t d;
    uint8_t e;
    uint8_t f;
} obis_code_t;

typedef struct {
    obis_code_t code;
    const char *name;
    const char *unit;
    double min_value;
    double max_value;
} obis_register_t;

typedef struct {
    obis_code_t code;
    double value;
    const char *unit;
} obis_value_t;

typedef enum {
    OBIS_OK,
    OBIS_BAD_CODE,
    OBIS_UNKNOWN_REGISTER,
    OBIS_BAD_VALUE,
    OBIS_BAD_UNIT,
    OBIS_OUT_OF_RANGE,
} obis_status_t;

typedef struct {
    uint32_t lines_seen;
    uint32_t accepted;
    uint32_t unknown;
    uint32_t bad_code;
    uint32_t bad_value;
    uint32_t bad_unit;
    uint32_t out_of_range;
} obis_stats_t;

int obis_parse_code(const char *text, obis_code_t *out);
const obis_register_t *obis_lookup(const obis_code_t *code);
size_t obis_register_count(void);
const obis_register_t *obis_register_at(size_t index);
obis_status_t obis_parse_line(const char *line, obis_value_t *out, const obis_register_t **reg_out);
void obis_format_code(char *buf, size_t len, const obis_code_t *code);

#endif
