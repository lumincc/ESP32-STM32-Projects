#include "obis.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const obis_register_t k_registers[] = {
    {{1, 0, 1, 8, 0, 255}, "energy_import", "Wh", 0.0, 10000000.0},
    {{1, 0, 2, 8, 0, 255}, "energy_export", "Wh", 0.0, 10000000.0},
    {{1, 0, 1, 7, 0, 255}, "power_import", "W", -100000.0, 100000.0},
    {{1, 0, 2, 7, 0, 255}, "power_export", "W", -100000.0, 100000.0},
    {{1, 0, 3, 7, 0, 255}, "reactive_power_import", "var", -100000.0, 100000.0},
    {{1, 0, 4, 7, 0, 255}, "reactive_power_export", "var", -100000.0, 100000.0},
    {{1, 0, 21, 7, 0, 255}, "voltage_l1", "V", 0.0, 500.0},
    {{1, 0, 51, 7, 0, 255}, "voltage_l2", "V", 0.0, 500.0},
    {{1, 0, 71, 7, 0, 255}, "voltage_l3", "V", 0.0, 500.0},
    {{1, 0, 31, 7, 0, 255}, "current_l1", "A", 0.0, 200.0},
    {{1, 0, 61, 7, 0, 255}, "current_l2", "A", 0.0, 200.0},
    {{1, 0, 81, 7, 0, 255}, "current_l3", "A", 0.0, 200.0},
};

static bool parse_group(const char **cursor, uint8_t *out)
{
    const char *p = *cursor;
    if (*p < '0' || *p > '9') {
        return false;
    }
    unsigned value = 0;
    while (*p >= '0' && *p <= '9') {
        value = value * 10u + (unsigned)(*p - '0');
        if (value > 255u) {
            return false;
        }
        p++;
    }
    *out = (uint8_t)value;
    *cursor = p;
    return true;
}

static bool expect_char(const char **cursor, char want)
{
    if (**cursor != want) {
        return false;
    }
    (*cursor)++;
    return true;
}

int obis_parse_code(const char *text, obis_code_t *out)
{
    if (text == NULL || out == NULL) {
        return -1;
    }
    const char *p = text;
    obis_code_t code;
    if (!parse_group(&p, &code.a) || !expect_char(&p, '-') || !parse_group(&p, &code.b) ||
        !expect_char(&p, ':') || !parse_group(&p, &code.c) || !expect_char(&p, '.') ||
        !parse_group(&p, &code.d) || !expect_char(&p, '.') || !parse_group(&p, &code.e) ||
        !expect_char(&p, '*') || !parse_group(&p, &code.f) || *p != '\0') {
        return -1;
    }
    *out = code;
    return 0;
}

static bool code_equal(const obis_code_t *x, const obis_code_t *y)
{
    return x->a == y->a && x->b == y->b && x->c == y->c && x->d == y->d && x->e == y->e &&
           x->f == y->f;
}

const obis_register_t *obis_lookup(const obis_code_t *code)
{
    if (code == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < sizeof(k_registers) / sizeof(k_registers[0]); i++) {
        if (code_equal(code, &k_registers[i].code)) {
            return &k_registers[i];
        }
    }
    return NULL;
}

size_t obis_register_count(void)
{
    return sizeof(k_registers) / sizeof(k_registers[0]);
}

const obis_register_t *obis_register_at(size_t index)
{
    if (index >= sizeof(k_registers) / sizeof(k_registers[0])) {
        return NULL;
    }
    return &k_registers[index];
}

static bool parse_decimal(const char *text, size_t len, double *out)
{
    size_t i = 0;
    if (i < len && (text[i] == '+' || text[i] == '-')) {
        i++;
    }
    size_t digits = 0;
    while (i < len && text[i] >= '0' && text[i] <= '9') {
        i++;
        digits++;
    }
    if (i < len && text[i] == '.') {
        i++;
        while (i < len && text[i] >= '0' && text[i] <= '9') {
            i++;
            digits++;
        }
    }
    if (digits == 0 || i != len) {
        return false;
    }
    char buf[64];
    if (len >= sizeof(buf)) {
        return false;
    }
    memcpy(buf, text, len);
    buf[len] = '\0';
    *out = strtod(buf, NULL);
    return true;
}

obis_status_t obis_parse_line(const char *line, obis_value_t *out, const obis_register_t **reg_out)
{
    if (reg_out != NULL) {
        *reg_out = NULL;
    }
    if (line == NULL || out == NULL) {
        return OBIS_BAD_CODE;
    }

    const char *p = line;
    if (strncmp(p, "OBIS ", 5) == 0) {
        p += 5;
    }

    const char *space = strchr(p, ' ');
    if (space == NULL) {
        obis_code_t ignored;
        return obis_parse_code(p, &ignored) == 0 ? OBIS_BAD_VALUE : OBIS_BAD_CODE;
    }
    char code_text[32];
    size_t code_len = (size_t)(space - p);
    if (code_len == 0 || code_len >= sizeof(code_text)) {
        return OBIS_BAD_CODE;
    }
    memcpy(code_text, p, code_len);
    code_text[code_len] = '\0';
    obis_code_t code;
    if (obis_parse_code(code_text, &code) != 0) {
        return OBIS_BAD_CODE;
    }

    const char *rest = space + 1;
    const char *value_end = strchr(rest, ' ');
    if (value_end == NULL) {
        double ignored;
        if (!parse_decimal(rest, strlen(rest), &ignored)) {
            return OBIS_BAD_VALUE;
        }
        return obis_lookup(&code) == NULL ? OBIS_UNKNOWN_REGISTER : OBIS_BAD_UNIT;
    }
    double value;
    if (!parse_decimal(rest, (size_t)(value_end - rest), &value)) {
        return OBIS_BAD_VALUE;
    }

    const char *unit = value_end + 1;
    size_t unit_len = strlen(unit);
    while (unit_len > 0 && (unit[unit_len - 1] == '\r' || unit[unit_len - 1] == '\n')) {
        unit_len--;
    }

    const obis_register_t *reg = obis_lookup(&code);
    if (reg == NULL) {
        return OBIS_UNKNOWN_REGISTER;
    }
    if (unit_len == 0 || memchr(unit, ' ', unit_len) != NULL ||
        strncmp(unit, reg->unit, unit_len) != 0 || unit_len != strlen(reg->unit)) {
        return OBIS_BAD_UNIT;
    }
    if (value < reg->min_value || value > reg->max_value) {
        return OBIS_OUT_OF_RANGE;
    }

    out->code = code;
    out->value = value;
    out->unit = reg->unit;
    if (reg_out != NULL) {
        *reg_out = reg;
    }
    return OBIS_OK;
}

void obis_format_code(char *buf, size_t len, const obis_code_t *code)
{
    if (buf == NULL || len == 0 || code == NULL) {
        return;
    }
    (void)snprintf(buf, len, "%u-%u:%u.%u.%u*%u", (unsigned)code->a, (unsigned)code->b,
                   (unsigned)code->c, (unsigned)code->d, (unsigned)code->e, (unsigned)code->f);
}
