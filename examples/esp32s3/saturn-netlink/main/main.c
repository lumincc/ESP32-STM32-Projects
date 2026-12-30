#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "driver/uart.h"
#include "sdkconfig.h"

static const char *TAG = "saturn-netlink";

#define HDLC_FLAG 0x7Eu
#define HDLC_ESC 0x7Du
#define PROTO_LCP 0x0021u
#define PROTO_LCP_ALT 0xC021u
#define PROTO_IPCP 0x8021u
#define LINE_CAP 128u
#define NO_CARRIER_TEXT "NO CARRIER"
#define NO_CARRIER_LEN (sizeof(NO_CARRIER_TEXT) - 1u)

typedef enum {
    DIAL_PPP,
    DIAL_WAIT,
    DIAL_MATCH,
    DIAL_IGNORE,
    DIAL_UNSUPPORTED
} dial_mode_t;

typedef struct {
    dial_mode_t mode;
    char game[3];
    bool ring;
} dial_t;

typedef enum {
    ANS_IDLE,
    ANS_RINGING,
    ANS_ANSWERING,
    ANS_CONNECTED,
    ANS_HANGUP
} answer_state_t;

typedef enum {
    PPP_STAGE_DEAD,
    PPP_STAGE_LCP,
    PPP_STAGE_IPCP,
    PPP_STAGE_NETWORK
} ppp_stage_t;

typedef struct {
    answer_state_t from;
    answer_state_t to;
} answer_transition_t;

static const answer_transition_t k_answer_transitions[] = {
    {ANS_IDLE, ANS_RINGING},
    {ANS_RINGING, ANS_ANSWERING},
    {ANS_ANSWERING, ANS_CONNECTED},
    {ANS_RINGING, ANS_HANGUP},
    {ANS_ANSWERING, ANS_HANGUP},
    {ANS_CONNECTED, ANS_HANGUP},
    {ANS_HANGUP, ANS_IDLE},
};

typedef struct {
    SemaphoreHandle_t mutex;
    answer_state_t answer;
    ppp_stage_t lcp_stage;
    ppp_stage_t ipcp_stage;
    dial_t last_dial;
    uint8_t peer_ip[4];
    uint8_t server_ip[4];
    uint32_t frames_ok;
    uint32_t frames_bad;
    uint32_t ppp_packets;
    uint32_t outbound_frames;
    uint32_t rings;
    char line[LINE_CAP];
    size_t line_len;
    size_t nc_index;
    bool in_frame;
    bool escaped;
    uint8_t frame_buf[CONFIG_SATURN_MAX_FRAME_LEN];
    size_t frame_len;
    uint16_t last_proto;
    uint8_t last_payload[CONFIG_SATURN_MAX_FRAME_LEN];
    size_t last_payload_len;
    uint8_t next_id;
} server_ctx_t;

static server_ctx_t g_ctx;

static bool transition_allowed(answer_state_t from, answer_state_t to)
{
    for (size_t i = 0; i < sizeof(k_answer_transitions) / sizeof(k_answer_transitions[0]); i++) {
        if (k_answer_transitions[i].from == from && k_answer_transitions[i].to == to) {
            return true;
        }
    }
    return false;
}

static const char *answer_name(answer_state_t state)
{
    switch (state) {
    case ANS_IDLE: return "IDLE";
    case ANS_RINGING: return "RINGING";
    case ANS_ANSWERING: return "ANSWERING";
    case ANS_CONNECTED: return "CONNECTED";
    case ANS_HANGUP: return "HANGUP";
    }
    return "UNKNOWN";
}

static const char *stage_name(ppp_stage_t stage)
{
    switch (stage) {
    case PPP_STAGE_DEAD: return "DEAD";
    case PPP_STAGE_LCP: return "LCP";
    case PPP_STAGE_IPCP: return "IPCP";
    case PPP_STAGE_NETWORK: return "NETWORK";
    }
    return "UNKNOWN";
}

static const char *dial_mode_name(dial_mode_t mode)
{
    switch (mode) {
    case DIAL_PPP: return "PPP";
    case DIAL_WAIT: return "WAIT";
    case DIAL_MATCH: return "MATCH";
    case DIAL_IGNORE: return "IGNORE";
    case DIAL_UNSUPPORTED: return "UNSUPPORTED";
    }
    return "UNKNOWN";
}

static bool str_eq_ci(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
        a++;
        b++;
    }
    return *a == *b;
}

static bool starts_with_ci(const char *text, const char *prefix)
{
    while (*prefix != '\0') {
        if (tolower((unsigned char)*text) != tolower((unsigned char)*prefix)) {
            return false;
        }
        text++;
        prefix++;
    }
    return true;
}

static void dial_parse(const char *text, dial_t *out)
{
    out->mode = DIAL_UNSUPPORTED;
    out->game[0] = '\0';
    out->game[1] = '\0';
    out->game[2] = '\0';
    out->ring = false;

    size_t len = strlen(text);
    if (len == 0 || strcmp(text, "0") == 0 || (len >= 2 && text[0] == '0' && text[1] == '0')) {
        out->mode = DIAL_IGNORE;
        return;
    }

    bool all_digits = true;
    for (size_t i = 0; i < len; i++) {
        if (!isdigit((unsigned char)text[i])) {
            all_digits = false;
            break;
        }
    }
    if (all_digits) {
        out->mode = DIAL_PPP;
        return;
    }

    if (len == 5 && text[0] == '#' && text[4] == '#' &&
        isdigit((unsigned char)text[2]) && isdigit((unsigned char)text[3])) {
        out->game[0] = text[2];
        out->game[1] = text[3];
        out->game[2] = '\0';
        if (text[1] == '0') {
            out->mode = DIAL_WAIT;
            out->ring = true;
            return;
        }
        if (text[1] == 'N') {
            out->mode = DIAL_MATCH;
            out->ring = true;
            return;
        }
    }
    out->mode = DIAL_UNSUPPORTED;
}

static uint16_t fcs16(const uint8_t *data, size_t len)
{
    uint16_t fcs = 0xFFFFu;
    for (size_t i = 0; i < len; i++) {
        fcs ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            if (fcs & 0x0001u) {
                fcs = (uint16_t)((fcs >> 1) ^ 0x8408u);
            } else {
                fcs >>= 1;
            }
        }
    }
    return (uint16_t)(fcs ^ 0xFFFFu);
}

static size_t build_hdlc_bytes(uint16_t proto, const uint8_t *payload, size_t payload_len,
                               uint8_t *out, size_t out_cap)
{
    uint8_t raw[CONFIG_SATURN_MAX_FRAME_LEN + 4u];
    raw[0] = (uint8_t)(proto >> 8);
    raw[1] = (uint8_t)(proto & 0xFFu);
    if (payload_len > 0) {
        memcpy(raw + 2, payload, payload_len);
    }
    uint16_t fcs = fcs16(raw, 2 + payload_len);
    raw[2 + payload_len] = (uint8_t)(fcs & 0xFFu);
    raw[3 + payload_len] = (uint8_t)(fcs >> 8);
    size_t raw_len = 4 + payload_len;

    size_t pos = 0;
    if (out_cap < 2) {
        return 0;
    }
    out[pos++] = HDLC_FLAG;
    for (size_t i = 0; i < raw_len; i++) {
        if (raw[i] == HDLC_FLAG || raw[i] == HDLC_ESC) {
            if (pos + 2 >= out_cap) {
                return 0;
            }
            out[pos++] = HDLC_ESC;
            out[pos++] = (uint8_t)(raw[i] ^ 0x20u);
        } else {
            if (pos + 1 >= out_cap) {
                return 0;
            }
            out[pos++] = raw[i];
        }
    }
    out[pos++] = HDLC_FLAG;
    return pos;
}

static void send_frame_unlocked(server_ctx_t *ctx, uint16_t proto, const uint8_t *payload, size_t payload_len)
{
    uint8_t out[CONFIG_SATURN_MAX_FRAME_LEN * 2u + 2u];
    size_t out_len = build_hdlc_bytes(proto, payload, payload_len, out, sizeof(out));
    if (out_len == 0) {
        ESP_LOGW(TAG, "outbound frame build failed proto=0x%04x len=%u", proto, (unsigned)payload_len);
        return;
    }
    ctx->last_proto = proto;
    if (payload_len <= sizeof(ctx->last_payload)) {
        memcpy(ctx->last_payload, payload, payload_len);
        ctx->last_payload_len = payload_len;
    }
    int written = uart_write_bytes(UART_NUM_1, out, out_len);
    if (written == (int)out_len) {
        ctx->outbound_frames++;
    } else {
        ESP_LOGW(TAG, "outbound write short: %d of %u", written, (unsigned)out_len);
    }
}

static uint8_t next_identifier(server_ctx_t *ctx)
{
    uint8_t id = ctx->next_id;
    ctx->next_id++;
    if (ctx->next_id == 0) {
        ctx->next_id = 1;
    }
    return id;
}

static void emit_connect_frames_unlocked(server_ctx_t *ctx)
{
    uint8_t lcp[14];
    uint8_t id = next_identifier(ctx);
    lcp[0] = 1;
    lcp[1] = id;
    lcp[2] = 0;
    lcp[3] = 14;
    lcp[4] = 0x01;
    lcp[5] = 4;
    lcp[6] = 0x05;
    lcp[7] = 0xDC;
    lcp[8] = 0x02;
    lcp[9] = 6;
    lcp[10] = 0;
    lcp[11] = 0;
    lcp[12] = 0;
    lcp[13] = 0;
    send_frame_unlocked(ctx, PROTO_LCP, lcp, sizeof(lcp));

    uint8_t ipcp[10];
    id = next_identifier(ctx);
    ipcp[0] = 1;
    ipcp[1] = id;
    ipcp[2] = 0;
    ipcp[3] = 10;
    ipcp[4] = 0x03;
    ipcp[5] = 6;
    memcpy(ipcp + 6, ctx->server_ip, 4);
    send_frame_unlocked(ctx, PROTO_IPCP, ipcp, sizeof(ipcp));
}

static void request_answer_unlocked(server_ctx_t *ctx, answer_state_t target)
{
    if (!transition_allowed(ctx->answer, target)) {
        ESP_LOGW(TAG, "invalid answer transition %s -> %s", answer_name(ctx->answer), answer_name(target));
        return;
    }
    answer_state_t from = ctx->answer;
    ctx->answer = target;
    ESP_LOGI(TAG, "answer %s -> %s", answer_name(from), answer_name(target));
    if (target == ANS_CONNECTED) {
        emit_connect_frames_unlocked(ctx);
    }
    if (target == ANS_HANGUP && transition_allowed(ctx->answer, ANS_IDLE)) {
        ctx->answer = ANS_IDLE;
        ESP_LOGI(TAG, "answer HANGUP -> IDLE");
    }
}

static void handle_lcp_unlocked(server_ctx_t *ctx, const uint8_t *payload, size_t payload_len)
{
    if (payload_len < 4) {
        ESP_LOGW(TAG, "LCP payload too short: %u", (unsigned)payload_len);
        return;
    }
    uint8_t code = payload[0];
    uint8_t id = payload[1];
    size_t declared = ((size_t)payload[2] << 8) | payload[3];
    if (declared < 4 || declared > payload_len) {
        ESP_LOGW(TAG, "LCP bad length field: %u payload %u", (unsigned)declared, (unsigned)payload_len);
        return;
    }
    const uint8_t *options = payload + 4;
    size_t options_len = declared - 4;

    if (code == 1) {
        uint8_t ack[CONFIG_SATURN_MAX_FRAME_LEN];
        ack[0] = 2;
        ack[1] = id;
        ack[2] = payload[2];
        ack[3] = payload[3];
        if (options_len > 0) {
            memcpy(ack + 4, options, options_len);
        }
        send_frame_unlocked(ctx, PROTO_LCP, ack, declared);
        ctx->lcp_stage = PPP_STAGE_LCP;
        ESP_LOGI(TAG, "LCP Configure-Request id=%u acked, options=%u", id, (unsigned)options_len);
    } else if (code == 5) {
        uint8_t ack[4] = {6, id, 0, 4};
        send_frame_unlocked(ctx, PROTO_LCP, ack, sizeof(ack));
        ctx->lcp_stage = PPP_STAGE_DEAD;
        ctx->ipcp_stage = PPP_STAGE_DEAD;
        ESP_LOGI(TAG, "LCP Terminate-Request id=%u acked, stages reset", id);
    } else {
        ESP_LOGI(TAG, "LCP code %u id=%u logged only", code, id);
    }
}

static void handle_ipcp_unlocked(server_ctx_t *ctx, const uint8_t *payload, size_t payload_len)
{
    if (payload_len < 4) {
        ESP_LOGW(TAG, "IPCP payload too short: %u", (unsigned)payload_len);
        return;
    }
    uint8_t code = payload[0];
    uint8_t id = payload[1];
    size_t declared = ((size_t)payload[2] << 8) | payload[3];
    if (declared < 4 || declared > payload_len) {
        ESP_LOGW(TAG, "IPCP bad length field: %u payload %u", (unsigned)declared, (unsigned)payload_len);
        return;
    }
    const uint8_t *options = payload + 4;
    size_t options_len = declared - 4;

    if (code == 1) {
        uint8_t ack[CONFIG_SATURN_MAX_FRAME_LEN];
        ack[0] = 2;
        ack[1] = id;
        ack[2] = payload[2];
        ack[3] = payload[3];
        size_t pos = 4;
        size_t off = 0;
        bool patched = false;
        while (off + 2 <= options_len) {
            uint8_t type = options[off];
            uint8_t olen = options[off + 1];
            if (olen < 2 || off + olen > options_len) {
                break;
            }
            if (type == 0x03 && olen == 6 && !patched) {
                bool zero = options[off + 2] == 0 && options[off + 3] == 0 &&
                            options[off + 4] == 0 && options[off + 5] == 0;
                const uint8_t *value = zero ? ctx->server_ip : options + off + 2;
                memcpy(ctx->peer_ip, value, 4);
                ack[pos++] = type;
                ack[pos++] = olen;
                memcpy(ack + pos, value, 4);
                pos += 4;
                patched = true;
                ESP_LOGI(TAG, "IPCP Configure-Request id=%u ip %u.%u.%u.%u -> %u.%u.%u.%u",
                         id, options[off + 2], options[off + 3], options[off + 4], options[off + 5],
                         value[0], value[1], value[2], value[3]);
            } else {
                memcpy(ack + pos, options + off, olen);
                pos += olen;
            }
            off += olen;
        }
        if (off < options_len) {
            size_t rest = options_len - off;
            memcpy(ack + pos, options + off, rest);
            pos += rest;
        }
        send_frame_unlocked(ctx, PROTO_IPCP, ack, pos);
        ctx->ipcp_stage = (ctx->lcp_stage == PPP_STAGE_LCP) ? PPP_STAGE_NETWORK : PPP_STAGE_IPCP;
        ESP_LOGI(TAG, "IPCP Configure-Request id=%u acked", id);
    } else if (code == 5) {
        uint8_t ack[4] = {6, id, 0, 4};
        send_frame_unlocked(ctx, PROTO_IPCP, ack, sizeof(ack));
        ctx->ipcp_stage = PPP_STAGE_DEAD;
        ESP_LOGI(TAG, "IPCP Terminate-Request id=%u acked", id);
    } else {
        ESP_LOGI(TAG, "IPCP code %u id=%u logged only", code, id);
    }
}

static void process_frame_unlocked(server_ctx_t *ctx)
{
    if (ctx->frame_len < 4) {
        ctx->frames_bad++;
        ESP_LOGW(TAG, "frame too short: %u", (unsigned)ctx->frame_len);
        return;
    }
    uint16_t received = (uint16_t)ctx->frame_buf[ctx->frame_len - 2] |
                        ((uint16_t)ctx->frame_buf[ctx->frame_len - 1] << 8);
    uint16_t computed = fcs16(ctx->frame_buf, ctx->frame_len - 2);
    if (received != computed) {
        ctx->frames_bad++;
        ESP_LOGW(TAG, "frame FCS mismatch received=0x%04x computed=0x%04x", received, computed);
        return;
    }
    ctx->frames_ok++;
    uint16_t proto = ((uint16_t)ctx->frame_buf[0] << 8) | ctx->frame_buf[1];
    const uint8_t *payload = ctx->frame_buf + 2;
    size_t payload_len = ctx->frame_len - 4;
    if (proto == PROTO_LCP || proto == PROTO_LCP_ALT) {
        ctx->ppp_packets++;
        handle_lcp_unlocked(ctx, payload, payload_len);
    } else if (proto == PROTO_IPCP) {
        ctx->ppp_packets++;
        handle_ipcp_unlocked(ctx, payload, payload_len);
    } else {
        ESP_LOGI(TAG, "PPP protocol 0x%04x logged only", proto);
    }
}

static void parse_dial_text_unlocked(server_ctx_t *ctx, const char *text)
{
    dial_t parsed;
    dial_parse(text, &parsed);
    ctx->last_dial = parsed;
    ESP_LOGI(TAG, "dial '%s' -> %s game='%s' ring=%d", text, dial_mode_name(parsed.mode),
             parsed.game, parsed.ring ? 1 : 0);
}

static void process_line_unlocked(server_ctx_t *ctx, const char *line)
{
    if (line[0] == '\0') {
        return;
    }
    if (str_eq_ci(line, "RING")) {
        ctx->rings++;
        request_answer_unlocked(ctx, ANS_RINGING);
        return;
    }
    if (str_eq_ci(line, "ATA")) {
        request_answer_unlocked(ctx, ANS_ANSWERING);
        return;
    }
    if (str_eq_ci(line, "ATH")) {
        request_answer_unlocked(ctx, ANS_HANGUP);
        return;
    }
    if (str_eq_ci(line, "CONNECT") || starts_with_ci(line, "CONNECT ")) {
        request_answer_unlocked(ctx, ANS_CONNECTED);
        return;
    }
    if (starts_with_ci(line, "ATD")) {
        char cleaned[LINE_CAP];
        size_t pos = 3;
        if (line[pos] == 'T' || line[pos] == 'P' || line[pos] == 't' || line[pos] == 'p') {
            pos++;
        }
        size_t n = 0;
        while (line[pos] != '\0' && n + 1 < sizeof(cleaned)) {
            cleaned[n++] = line[pos++];
        }
        cleaned[n] = '\0';
        while (n > 0 && (cleaned[n - 1] == ';' || cleaned[n - 1] == ' ')) {
            cleaned[--n] = '\0';
        }
        parse_dial_text_unlocked(ctx, cleaned);
        return;
    }
    if (isdigit((unsigned char)line[0]) || line[0] == '#') {
        parse_dial_text_unlocked(ctx, line);
        return;
    }
    ESP_LOGI(TAG, "unhandled line '%s'", line);
}

static void feed_byte(server_ctx_t *ctx, uint8_t byte)
{
    xSemaphoreTake(ctx->mutex, portMAX_DELAY);

    if (byte == HDLC_FLAG) {
        if (ctx->in_frame && ctx->frame_len > 0) {
            process_frame_unlocked(ctx);
            ctx->frame_len = 0;
        }
        ctx->in_frame = true;
        ctx->escaped = false;
        xSemaphoreGive(ctx->mutex);
        return;
    }

    if (ctx->in_frame) {
        if (ctx->escaped) {
            ctx->escaped = false;
            byte = (uint8_t)(byte ^ 0x20u);
        } else if (byte == HDLC_ESC) {
            ctx->escaped = true;
            xSemaphoreGive(ctx->mutex);
            return;
        }
        if (ctx->frame_len >= sizeof(ctx->frame_buf)) {
            ctx->frames_bad++;
            ctx->frame_len = 0;
            ctx->in_frame = false;
            xSemaphoreGive(ctx->mutex);
            return;
        }
        ctx->frame_buf[ctx->frame_len++] = byte;
        xSemaphoreGive(ctx->mutex);
        return;
    }

    if (ctx->nc_index < NO_CARRIER_LEN && byte == (uint8_t)NO_CARRIER_TEXT[ctx->nc_index]) {
        ctx->nc_index++;
        if (ctx->nc_index == NO_CARRIER_LEN) {
            ctx->nc_index = 0;
            request_answer_unlocked(ctx, ANS_HANGUP);
        }
    } else if (byte == (uint8_t)'N') {
        ctx->nc_index = 1;
    } else {
        ctx->nc_index = 0;
    }

    if (byte == '\r' || byte == '\n') {
        if (ctx->line_len > 0) {
            ctx->line[ctx->line_len] = '\0';
            process_line_unlocked(ctx, ctx->line);
            ctx->line_len = 0;
        }
    } else if (byte >= 0x20u && byte < 0x7Fu) {
        if (ctx->line_len + 1 < LINE_CAP) {
            ctx->line[ctx->line_len++] = (char)byte;
        } else {
            ctx->line_len = 0;
        }
    }
    xSemaphoreGive(ctx->mutex);
}

static bool test_dial_parse(void)
{
    dial_t d;
    dial_parse("123456", &d);
    if (d.mode != DIAL_PPP) return false;
    dial_parse("#012#", &d);
    if (d.mode != DIAL_WAIT || strcmp(d.game, "12") != 0 || !d.ring) return false;
    dial_parse("#N34#", &d);
    if (d.mode != DIAL_MATCH || strcmp(d.game, "34") != 0 || !d.ring) return false;
    dial_parse("", &d);
    if (d.mode != DIAL_IGNORE) return false;
    dial_parse("0", &d);
    if (d.mode != DIAL_IGNORE) return false;
    dial_parse("00123", &d);
    if (d.mode != DIAL_IGNORE) return false;
    dial_parse("12a", &d);
    if (d.mode != DIAL_UNSUPPORTED) return false;
    dial_parse("#123#", &d);
    if (d.mode != DIAL_UNSUPPORTED) return false;
    return true;
}

static bool test_answer_table(void)
{
    if (!transition_allowed(ANS_IDLE, ANS_RINGING)) return false;
    if (!transition_allowed(ANS_RINGING, ANS_ANSWERING)) return false;
    if (!transition_allowed(ANS_ANSWERING, ANS_CONNECTED)) return false;
    if (!transition_allowed(ANS_CONNECTED, ANS_HANGUP)) return false;
    if (transition_allowed(ANS_IDLE, ANS_ANSWERING)) return false;
    return true;
}

static bool test_lcp_ack(server_ctx_t *ctx)
{
    uint8_t request[8] = {1, 0x42, 0, 8, 0x01, 4, 0x05, 0xDC};
    uint8_t frame[CONFIG_SATURN_MAX_FRAME_LEN * 2u + 2u];
    size_t frame_len = build_hdlc_bytes(PROTO_LCP, request, sizeof(request), frame, sizeof(frame));
    if (frame_len == 0) return false;
    uint32_t before = ctx->outbound_frames;
    for (size_t i = 0; i < frame_len; i++) {
        feed_byte(ctx, frame[i]);
    }
    if (ctx->outbound_frames != before + 1) return false;
    if (ctx->last_proto != PROTO_LCP || ctx->last_payload_len != 8) return false;
    if (ctx->last_payload[0] != 2 || ctx->last_payload[1] != 0x42) return false;
    if (memcmp(ctx->last_payload + 4, request + 4, 4) != 0) return false;
    return true;
}

static bool test_ipcp_ack(server_ctx_t *ctx)
{
    uint8_t request[12] = {1, 0x07, 0, 12, 0x03, 6, 0, 0, 0, 0};
    uint8_t frame[CONFIG_SATURN_MAX_FRAME_LEN * 2u + 2u];
    size_t frame_len = build_hdlc_bytes(PROTO_IPCP, request, sizeof(request), frame, sizeof(frame));
    if (frame_len == 0) return false;
    uint32_t before = ctx->outbound_frames;
    for (size_t i = 0; i < frame_len; i++) {
        feed_byte(ctx, frame[i]);
    }
    if (ctx->outbound_frames != before + 1) return false;
    if (ctx->last_proto != PROTO_IPCP || ctx->last_payload_len != 12) return false;
    if (ctx->last_payload[0] != 2 || ctx->last_payload[1] != 0x07) return false;
    if (ctx->last_payload[4] != 0x03 || ctx->last_payload[5] != 6) return false;
    if (memcmp(ctx->last_payload + 6, ctx->server_ip, 4) != 0) return false;
    return true;
}

static void run_self_test(const char *name, bool ok)
{
    if (ok) {
        ESP_LOGI(TAG, "self-test PASS: %s", name);
    } else {
        ESP_LOGI(TAG, "self-test FAIL: %s", name);
    }
}

static void run_self_tests(server_ctx_t *ctx)
{
    bool all = true;
    bool ok = test_dial_parse();
    all = all && ok;
    run_self_test("dial_parse", ok);
    ok = test_answer_table();
    all = all && ok;
    run_self_test("answer_transition_table", ok);
    ok = test_lcp_ack(ctx);
    all = all && ok;
    run_self_test("hdlc_lcp_configure_ack", ok);
    ok = test_ipcp_ack(ctx);
    all = all && ok;
    run_self_test("ipcp_zero_ip_ack", ok);
    if (all) {
        ESP_LOGI(TAG, "self-test PASS");
    }
}

static void uart_task(void *arg)
{
    server_ctx_t *ctx = (server_ctx_t *)arg;
    uint8_t buffer[256];
    for (;;) {
        int n = uart_read_bytes(UART_NUM_1, buffer, sizeof(buffer), pdMS_TO_TICKS(1000));
        for (int i = 0; i < n; i++) {
            feed_byte(ctx, buffer[i]);
        }
    }
}

static void heartbeat_task(void *arg)
{
    server_ctx_t *ctx = (server_ctx_t *)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(CONFIG_SATURN_HEARTBEAT_S * 1000));
        xSemaphoreTake(ctx->mutex, portMAX_DELAY);
        ESP_LOGI(TAG, "heartbeat state=%s lcp=%s ipcp=%s frames_ok=%u frames_bad=%u ppp_packets=%u outbound=%u rings=%u uptime=%lld s",
                 answer_name(ctx->answer), stage_name(ctx->lcp_stage), stage_name(ctx->ipcp_stage),
                 (unsigned)ctx->frames_ok, (unsigned)ctx->frames_bad, (unsigned)ctx->ppp_packets,
                 (unsigned)ctx->outbound_frames, (unsigned)ctx->rings,
                 (long long)(esp_timer_get_time() / 1000000LL));
        xSemaphoreGive(ctx->mutex);
    }
}

void app_main(void)
{
    g_ctx.mutex = xSemaphoreCreateMutex();
    g_ctx.answer = ANS_IDLE;
    g_ctx.lcp_stage = PPP_STAGE_DEAD;
    g_ctx.ipcp_stage = PPP_STAGE_DEAD;
    g_ctx.server_ip[0] = CONFIG_SATURN_SERVER_IP1;
    g_ctx.server_ip[1] = CONFIG_SATURN_SERVER_IP2;
    g_ctx.server_ip[2] = CONFIG_SATURN_SERVER_IP3;
    g_ctx.server_ip[3] = CONFIG_SATURN_SERVER_IP4;
    g_ctx.last_dial.mode = DIAL_UNSUPPORTED;
    g_ctx.next_id = 1;

    uart_config_t uart_cfg = {
        .baud_rate = CONFIG_SATURN_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &uart_cfg));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_SATURN_UART_TX_GPIO,
                                 CONFIG_SATURN_UART_RX_GPIO, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, CONFIG_SATURN_MAX_FRAME_LEN, 256, 0, NULL, 0));

    ESP_LOGI(TAG, "Saturn NetLink server ready: TX GPIO %d, RX GPIO %d, %d baud, max frame %d bytes",
             CONFIG_SATURN_UART_TX_GPIO, CONFIG_SATURN_UART_RX_GPIO,
             CONFIG_SATURN_UART_BAUD, CONFIG_SATURN_MAX_FRAME_LEN);

    run_self_tests(&g_ctx);

    xTaskCreate(uart_task, "uart_task", 8192, &g_ctx, 5, NULL);
    xTaskCreate(heartbeat_task, "heartbeat_task", 4096, &g_ctx, 3, NULL);
}
