#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_console.h"
#include "esp_err.h"
#include "esp_log.h"

#define TAG "fido2-key"

#define CTAPHID_REPORT_LEN 64
#define CTAPHID_HEADER_LEN 7
#define CTAPHID_PAYLOAD_PER_PKT (CTAPHID_REPORT_LEN - CTAPHID_HEADER_LEN)
#define CTAPHID_MAX_MSG CONFIG_FIDO2_KEY_MAX_MSG_SIZE
#define CTAPHID_BROADCAST_CID 0xFFFFFFFFu

#define CMD_PING 0x01
#define CMD_MSG 0x02
#define CMD_INIT 0x03
#define CMD_WRAP 0x06
#define CMD_KEEPALIVE 0x0B
#define CMD_STATUS 0x0C
#define CMD_CANCEL 0x11
#define CMD_CONTINUATION 0x80

#define ERR_INVALID_CID 0x01
#define ERR_INVALID_CMD 0x02
#define ERR_INVALID_PARSE 0x03
#define ERR_INVALID_LEN 0x04
#define ERR_INVALID_SEQ 0x05
#define ERR_INVALID_CHANNEL 0x06
#define ERR_TRANSPORT_ERROR 0x07
#define ERR_HANDSHAKE_FAILED 0x08

#define CTAP2_CMD_GET_INFO 0x02
#define CTAP2_ERR_INVALID_COMMAND 0x11
#define CTAP2_ERR_INVALID_CBOR 0x12

typedef void (*ctaphid_send_fn)(const uint8_t *report, size_t len, void *ctx);

typedef struct {
    ctaphid_send_fn send;
    void *send_ctx;
    uint32_t channel_cid;
    bool channel_established;
    bool assembling;
    uint32_t asm_cid;
    uint8_t asm_cmd;
    uint16_t asm_expected;
    uint16_t asm_received;
    uint16_t asm_next_seq;
    uint8_t asm_buf[CTAPHID_MAX_MSG];
} ctaphid_ctx_t;

static uint16_t read_le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

static void write_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static void ctaphid_send_packet(ctaphid_ctx_t *ctx, uint32_t cid, uint8_t cmd,
                                uint16_t params, const uint8_t *payload, size_t len)
{
    uint8_t report[CTAPHID_REPORT_LEN];
    memset(report, 0, sizeof(report));
    write_le32(report, cid);
    report[4] = cmd;
    write_le16(report + 5, params);
    if (len > 0) {
        memcpy(report + CTAPHID_HEADER_LEN, payload, len);
    }
    ctx->send(report, CTAPHID_REPORT_LEN, ctx->send_ctx);
}

static void ctaphid_send_message(ctaphid_ctx_t *ctx, uint32_t cid, uint8_t cmd,
                                 const uint8_t *payload, size_t len)
{
    if (len > CTAPHID_MAX_MSG) {
        return;
    }
    size_t first = len < CTAPHID_PAYLOAD_PER_PKT ? len : CTAPHID_PAYLOAD_PER_PKT;
    ctaphid_send_packet(ctx, cid, cmd, (uint16_t)len, payload, first);
    size_t off = first;
    uint16_t seq = 0;
    while (off < len) {
        size_t chunk = len - off < CTAPHID_PAYLOAD_PER_PKT ? len - off
                                                           : CTAPHID_PAYLOAD_PER_PKT;
        ctaphid_send_packet(ctx, cid, CMD_CONTINUATION, seq, payload + off, chunk);
        off += chunk;
        seq++;
    }
}

static void ctaphid_send_status(ctaphid_ctx_t *ctx, uint32_t cid, uint8_t error)
{
    ctaphid_send_packet(ctx, cid, CMD_STATUS, error, NULL, 0);
}

/* ------------------------------------------------------------------ */
/* ------------------------------------------------------------------ */
/* Minimal CBOR: validity skip and getInfo encoding                    */
/* ------------------------------------------------------------------ */

static bool cbor_skip(const uint8_t **pp, const uint8_t *end)
{
    const uint8_t *p = *pp;
    if (p >= end) {
        return false;
    }
    uint8_t head = *p++;
    int major = head >> 5;
    int info = head & 0x1F;
    uint64_t arg = 0;
    if (info < 24) {
        arg = (uint64_t)info;
    } else if (info == 24) {
        if (p >= end) {
            return false;
        }
        arg = *p++;
    } else if (info == 25) {
        if (end - p < 2) {
            return false;
        }
        arg = ((uint64_t)p[0] << 8) | p[1];
        p += 2;
    } else if (info == 26) {
        if (end - p < 4) {
            return false;
        }
        arg = ((uint64_t)p[0] << 24) | ((uint64_t)p[1] << 16) |
              ((uint64_t)p[2] << 8) | p[3];
        p += 4;
    } else if (info == 27) {
        if (end - p < 8) {
            return false;
        }
        arg = 0;
        for (int i = 0; i < 8; i++) {
            arg = (arg << 8) | p[i];
        }
        p += 8;
    } else {
        return false; /* indefinite lengths and reserved */
    }
    switch (major) {
    case 0:
    case 1:
    case 7:
        break;
    case 2:
    case 3:
        if ((uint64_t)(end - p) < arg) {
            return false;
        }
        p += (size_t)arg;
        break;
    case 4:
        for (uint64_t i = 0; i < arg; i++) {
            if (!cbor_skip(&p, end)) {
                return false;
            }
        }
        break;
    case 5:
        for (uint64_t i = 0; i < arg * 2; i++) {
            if (!cbor_skip(&p, end)) {
                return false;
            }
        }
        break;
    default:
        return false;
    }
    *pp = p;
    return true;
}

static bool cbor_valid(const uint8_t *data, size_t len)
{
    const uint8_t *p = data;
    const uint8_t *end = data + len;
    if (!cbor_skip(&p, end)) {
        return false;
    }
    return p == end;
}

static size_t enc_head(uint8_t *buf, size_t off, int major, uint64_t arg)
{
    if (arg < 24) {
        buf[off++] = (uint8_t)((major << 5) | (int)arg);
    } else if (arg <= 0xFF) {
        buf[off++] = (uint8_t)((major << 5) | 24);
        buf[off++] = (uint8_t)arg;
    } else if (arg <= 0xFFFF) {
        buf[off++] = (uint8_t)((major << 5) | 25);
        buf[off++] = (uint8_t)(arg >> 8);
        buf[off++] = (uint8_t)arg;
    } else {
        buf[off++] = (uint8_t)((major << 5) | 26);
        buf[off++] = (uint8_t)(arg >> 24);
        buf[off++] = (uint8_t)(arg >> 16);
        buf[off++] = (uint8_t)(arg >> 8);
        buf[off++] = (uint8_t)arg;
    }
    return off;
}

static size_t enc_text(uint8_t *buf, size_t off, const char *text)
{
    size_t len = strlen(text);
    off = enc_head(buf, off, 3, (uint64_t)len);
    memcpy(buf + off, text, len);
    return off + len;
}

static size_t build_get_info(uint8_t *buf, size_t cap)
{
    size_t off = 0;
    off = enc_head(buf, off, 5, 5); /* map(5) */
    /* 1: versions */
    off = enc_head(buf, off, 0, 1);
    off = enc_head(buf, off, 4, 2);
    off = enc_text(buf, off, "FIDO_2_0");
    off = enc_text(buf, off, "FIDO_2_1");
    /* 2: extensions */
    off = enc_head(buf, off, 0, 2);
    off = enc_head(buf, off, 4, 0);
    /* 3: aaguid */
    off = enc_head(buf, off, 0, 3);
    off = enc_head(buf, off, 2, 16);
    memset(buf + off, 0, 16);
    off += 16;
    /* 4: options */
    off = enc_head(buf, off, 0, 4);
    off = enc_head(buf, off, 5, 3);
    off = enc_text(buf, off, "up");
    buf[off++] = 0xF5; /* true */
    off = enc_text(buf, off, "rk");
    buf[off++] = 0xF4; /* false */
    off = enc_text(buf, off, "uv");
    buf[off++] = 0xF4; /* false */
    /* 5: maxMsgSize */
    off = enc_head(buf, off, 0, 5);
    off = enc_head(buf, off, 0, (uint64_t)CTAPHID_MAX_MSG);
    return off < cap ? off : 0;
}

static void ctap2_dispatch(ctaphid_ctx_t *ctx, uint32_t cid, uint8_t cmd,
                           const uint8_t *payload, size_t len)
{
    uint8_t out[CTAPHID_MAX_MSG + 1];
    out[0] = cmd; /* wrapped response carries the command byte first */
    size_t out_len;
    if (cmd == CTAP2_CMD_GET_INFO && (len == 0 || cbor_valid(payload, len))) {
        size_t body = build_get_info(out + 1, sizeof(out) - 1);
        if (body == 0) {
            out[1] = CTAP2_ERR_INVALID_COMMAND;
            out_len = 2;
        } else {
            out_len = body + 1;
        }
    } else if (cmd == CTAP2_CMD_GET_INFO) {
        out[1] = CTAP2_ERR_INVALID_CBOR;
        out_len = 2;
    } else {
        out[1] = CTAP2_ERR_INVALID_COMMAND;
        out_len = 2;
    }
    ctaphid_send_message(ctx, cid, CMD_WRAP, out, out_len);
}

/* ------------------------------------------------------------------ */
/* CTAPHID message handling                                            */
/* ------------------------------------------------------------------ */

static void ctaphid_handle_message(ctaphid_ctx_t *ctx, uint32_t cid, uint8_t cmd,
                                   const uint8_t *payload, size_t len)
{
    switch (cmd) {
    case CMD_PING:
        ctaphid_send_message(ctx, cid, CMD_PING, payload, len);
        break;
    case CMD_WRAP:
        if (len < 1) {
            ctaphid_send_status(ctx, cid, ERR_INVALID_PARSE);
            break;
        }
        ESP_LOGI(TAG, "WRAP cmd 0x%02X payload %u bytes", payload[0], (unsigned)len);
        ctap2_dispatch(ctx, cid, payload[0], payload + 1, len - 1);
        break;
    case CMD_MSG:
    default:
        ctaphid_send_status(ctx, cid, ERR_INVALID_CMD);
        break;
    }
}

static void ctaphid_handle_init(ctaphid_ctx_t *ctx, uint16_t params)
{
    uint32_t new_cid = params;
    uint8_t payload[4];
    payload[0] = 0x02; /* protocol version: FIDO_2_1 */
    write_le16(payload + 1, (uint16_t)CTAPHID_MAX_MSG);
    payload[3] = 0x00; /* CBOR version */
    uint8_t report[CTAPHID_REPORT_LEN];
    memset(report, 0, sizeof(report));
    write_le32(report, new_cid);
    report[4] = CMD_INIT;
    write_le16(report + 5, 0x0200); /* BCD version */
    memcpy(report + CTAPHID_HEADER_LEN, payload, sizeof(payload));
    ctx->send(report, CTAPHID_REPORT_LEN, ctx->send_ctx);
    ctx->channel_cid = new_cid;
    ctx->channel_established = true;
    ESP_LOGI(TAG, "INIT: channel 0x%08X established", new_cid);
}

static void ctaphid_init_ctx(ctaphid_ctx_t *ctx, ctaphid_send_fn send, void *send_ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->send = send;
    ctx->send_ctx = send_ctx;
}

void ctaphid_feed(ctaphid_ctx_t *ctx, const uint8_t *report, size_t len)
{
    if (len < CTAPHID_HEADER_LEN) {
        return;
    }
    uint32_t cid = read_le32(report);
    uint8_t cmd = report[4];
    uint16_t params = read_le16(report + 5);
    const uint8_t *payload = report + CTAPHID_HEADER_LEN;
    size_t payload_len = len - CTAPHID_HEADER_LEN;

    if (cmd == CMD_INIT) {
        if (cid != CTAPHID_BROADCAST_CID) {
            ctaphid_send_status(ctx, cid, ERR_INVALID_CID);
            return;
        }
        ctx->assembling = false;
        ctaphid_handle_init(ctx, params);
        return;
    }
    if (cmd == CMD_CANCEL) {
        ctx->assembling = false;
        return;
    }
    if (cmd == CMD_KEEPALIVE) {
        ESP_LOGI(TAG, "keep-alive: operation %u, state %u",
                 params, payload_len > 0 ? payload[0] : 0);
        return;
    }
    if (cmd == CMD_CONTINUATION) {
        if (!ctx->assembling || cid != ctx->asm_cid || params != ctx->asm_next_seq) {
            ctaphid_send_status(ctx, cid, ERR_INVALID_SEQ);
            ctx->assembling = false;
            return;
        }
        size_t room = (size_t)ctx->asm_expected - ctx->asm_received;
        size_t take = payload_len < room ? payload_len : room;
        memcpy(ctx->asm_buf + ctx->asm_received, payload, take);
        ctx->asm_received += (uint16_t)take;
        ctx->asm_next_seq++;
        if (ctx->asm_received >= ctx->asm_expected) {
            uint8_t done_cmd = ctx->asm_cmd;
            uint32_t done_cid = ctx->asm_cid;
            uint16_t done_len = ctx->asm_expected;
            ctx->assembling = false;
            ctaphid_handle_message(ctx, done_cid, done_cmd, ctx->asm_buf, done_len);
        }
        return;
    }
    if (!ctx->channel_established || cid != ctx->channel_cid) {
        ctaphid_send_status(ctx, cid, ERR_INVALID_CID);
        return;
    }
    if (params > CTAPHID_MAX_MSG) {
        ctaphid_send_status(ctx, cid, ERR_INVALID_LEN);
        return;
    }
    if (params <= CTAPHID_PAYLOAD_PER_PKT) {
        ctaphid_handle_message(ctx, cid, cmd, payload, params);
        return;
    }
    ctx->assembling = true;
    ctx->asm_cid = cid;
    ctx->asm_cmd = cmd;
    ctx->asm_expected = params;
    ctx->asm_received = (uint16_t)payload_len;
    ctx->asm_next_seq = 0;
    memcpy(ctx->asm_buf, payload, payload_len);
}

/* ------------------------------------------------------------------ */
/* ------------------------------------------------------------------ */
/* Console front end                                                   */

static ctaphid_ctx_t g_ctx;
static bool g_capture;
static uint8_t g_captured[4][CTAPHID_REPORT_LEN];
static int g_capture_count;

static void print_hex(const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        printf("%02x", data[i]);
    }
}

static void console_send(const uint8_t *report, size_t len, void *ctx)
{
    (void)ctx;
    if (g_capture) {
        if (g_capture_count < 4) {
            memcpy(g_captured[g_capture_count], report, len);
        }
        g_capture_count++;
    }
    printf("tx: ");
    print_hex(report, len);
    printf("\n");
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static int parse_hex(const char *str, uint8_t *out, size_t cap)
{
    size_t used = 0;
    int hi = -1;
    for (const char *p = str; *p; p++) {
        if (*p == ' ') {
            continue;
        }
        int v = hex_val(*p);
        if (v < 0) {
            return -1;
        }
        if (hi < 0) {
            hi = v;
        } else {
            if (used >= cap) {
                return -1;
            }
            out[used++] = (uint8_t)((hi << 4) | v);
            hi = -1;
        }
    }
    return hi < 0 ? (int)used : -1;
}

static int ctaphid_cmd(int argc, char **argv)
{
    if (argc != 2) {
        printf("usage: ctaphid <64-byte report as hex>\n");
        return 1;
    }
    uint8_t report[CTAPHID_REPORT_LEN];
    int len = parse_hex(argv[1], report, sizeof(report));
    if (len != CTAPHID_REPORT_LEN) {
        printf("need exactly 64 bytes of hex (128 hex chars)\n");
        return 1;
    }
    g_capture = false;
    ctaphid_feed(&g_ctx, report, len);
    return 0;
}

static void feed_init(uint32_t cid)
{
    uint8_t report[CTAPHID_REPORT_LEN] = {0};
    write_le32(report, CTAPHID_BROADCAST_CID);
    report[4] = CMD_INIT;
    write_le16(report + 5, (uint16_t)cid);
    ctaphid_feed(&g_ctx, report, sizeof(report));
}

static void feed_simple(uint32_t cid, uint8_t cmd, const uint8_t *payload, size_t len)
{
    uint8_t report[CTAPHID_REPORT_LEN] = {0};
    write_le32(report, cid);
    report[4] = cmd;
    write_le16(report + 5, (uint16_t)len);
    memcpy(report + CTAPHID_HEADER_LEN, payload, len);
    ctaphid_feed(&g_ctx, report, sizeof(report));
}

static bool selftest(void)
{
    bool ok = true;
    g_capture = true;
    g_capture_count = 0;
    feed_init(0x3344u);
    if (g_capture_count != 1 || g_captured[0][4] != CMD_INIT ||
        read_le32(g_captured[0]) != 0x3344u ||
        read_le16(g_captured[0] + 5) != 0x0200) {
        ESP_LOGE(TAG, "selftest: INIT response mismatch");
        ok = false;
    }
    g_capture_count = 0;
    const char *ping = "hello";
    feed_simple(0x3344u, CMD_PING, (const uint8_t *)ping, strlen(ping));
    if (g_capture_count != 1 || g_captured[0][4] != CMD_PING ||
        memcmp(g_captured[0] + CTAPHID_HEADER_LEN, ping, strlen(ping)) != 0) {
        ESP_LOGE(TAG, "selftest: PING echo mismatch");
        ok = false;
    }
    g_capture_count = 0;
    uint8_t wrap[1] = {CTAP2_CMD_GET_INFO};
    feed_simple(0x3344u, CMD_WRAP, wrap, sizeof(wrap));
    if (g_capture_count != 1 || g_captured[0][4] != CMD_WRAP ||
        g_captured[0][CTAPHID_HEADER_LEN] != CTAP2_CMD_GET_INFO ||
        g_captured[0][CTAPHID_HEADER_LEN + 1] != 0xA5) {
        ESP_LOGE(TAG, "selftest: WRAP getInfo response mismatch");
        ok = false;
    }
    g_capture = false;
    ESP_LOGI(TAG, "selftest: %s", ok ? "PASS" : "FAIL");
    return ok;
}

void app_main(void)
{
    ctaphid_init_ctx(&g_ctx, console_send, NULL);

#if CONFIG_FIDO2_KEY_SELFTEST
    selftest();
#endif

    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "fido2>";
    repl_config.max_cmdline_length = 256;
    esp_console_dev_usb_serial_jtag_config_t dev_config =
        ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    esp_console_repl_t *repl = NULL;
    ESP_ERROR_CHECK(esp_console_new_repl_usb_serial_jtag(&dev_config, &repl_config, &repl));

    esp_console_register_help_command();
    const esp_console_cmd_t cmd = {
        .command = "ctaphid",
        .help = "ctaphid <64-byte report as hex>  feed a raw CTAPHID report",
        .hint = NULL,
        .func = &ctaphid_cmd,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));

    ESP_ERROR_CHECK(esp_console_start_repl(repl));
    ESP_LOGI(TAG, "fido2-key ready (CTAP frame processing; no USB HID device stack)");
}
