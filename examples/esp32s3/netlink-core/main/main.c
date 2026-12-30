#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "sdkconfig.h"

static const char *TAG = "netlink";

#define NL_PAYLOAD 128
#define NL_MAX_CHUNKS 5

#define HDLC_FLAG 0x7E
#define HDLC_ESC 0x7D
#define HDLC_ESC_FLAG 0x20
#define HDLC_ESC_ESC 0x60

#define PPP_LCP 0x0021
#define PPP_LCP_ALT 0xC021
#define PPP_IPCP 0x8021

typedef enum {
    DIAL_PPP,
    DIAL_WAIT,
    DIAL_MATCH,
    DIAL_IGNORE,
    DIAL_UNSUPPORTED,
} dial_mode_t;

typedef struct {
    dial_mode_t mode;
    uint8_t ip[4];
    char game[3];
    bool ring;
} dial_t;

typedef enum {
    ST_IDLE,
    ST_DIALING,
    ST_WAITING_ANSWER,
    ST_CONNECTED,
    ST_HANGUP,
} call_state_t;

typedef struct {
    call_state_t state;
    dial_t last_dial;
    uint32_t frames_ok;
    uint32_t frames_bad;
    uint32_t ppp_packets;
    uint32_t outbound_frames;
    size_t nc_idx;
    char line[64];
    size_t line_len;
} core_state_t;

static core_state_t core;
static SemaphoreHandle_t core_mutex;
static bool uart_ready;

static void core_lock(void)
{
    if (core_mutex != NULL) {
        (void)xSemaphoreTake(core_mutex, portMAX_DELAY);
    }
}

static void core_unlock(void)
{
    if (core_mutex != NULL) {
        (void)xSemaphoreGive(core_mutex);
    }
}

static const char *dial_mode_name(dial_mode_t mode)
{
    switch (mode) {
    case DIAL_PPP:
        return "PPP";
    case DIAL_WAIT:
        return "WAIT";
    case DIAL_MATCH:
        return "MATCH";
    case DIAL_IGNORE:
        return "IGNORE";
    case DIAL_UNSUPPORTED:
        return "UNSUPPORTED";
    }
    return "UNSUPPORTED";
}

static const char *call_state_name(call_state_t state)
{
    switch (state) {
    case ST_IDLE:
        return "IDLE";
    case ST_DIALING:
        return "DIALING";
    case ST_WAITING_ANSWER:
        return "WAITING_ANSWER";
    case ST_CONNECTED:
        return "CONNECTED";
    case ST_HANGUP:
        return "HANGUP";
    }
    return "IDLE";
}

static dial_t dial_parse(const char *number)
{
    dial_t result;
    memset(&result, 0, sizeof(result));
    result.mode = DIAL_UNSUPPORTED;
    if (number == NULL) {
        ESP_LOGI(TAG, "dial parse (null) -> %s", dial_mode_name(result.mode));
        return result;
    }
    size_t len = strlen(number);
    if (len == 0 || strcmp(number, "0") == 0 ||
        (len >= 2 && number[0] == '0' && number[1] == '0')) {
        result.mode = DIAL_IGNORE;
    } else if (len == 5 && number[0] == '#' && number[4] == '#' && isdigit((unsigned char)number[2]) &&
               isdigit((unsigned char)number[3])) {
        if (number[1] == '0') {
            result.mode = DIAL_WAIT;
            result.game[0] = number[2];
            result.game[1] = number[3];
            result.game[2] = '\0';
            result.ring = true;
        } else if (number[1] == 'N') {
            result.mode = DIAL_MATCH;
            result.game[0] = number[2];
            result.game[1] = number[3];
            result.game[2] = '\0';
            result.ring = true;
        }
    } else {
        bool all_digits = len > 0;
        for (size_t i = 0; i < len; i++) {
            if (!isdigit((unsigned char)number[i])) {
                all_digits = false;
                break;
            }
        }
        if (all_digits) {
            result.mode = DIAL_PPP;
        }
    }
    ESP_LOGI(TAG, "dial parse \"%s\" -> %s game=\"%s\" ring=%d ip=%u.%u.%u.%u", number,
             dial_mode_name(result.mode), result.game, result.ring ? 1 : 0, (unsigned)result.ip[0],
             (unsigned)result.ip[1], (unsigned)result.ip[2], (unsigned)result.ip[3]);
    return result;
}

static bool call_can_transition(call_state_t from, call_state_t to)
{
    switch (from) {
    case ST_IDLE:
        return to == ST_DIALING || to == ST_WAITING_ANSWER;
    case ST_DIALING:
        return to == ST_WAITING_ANSWER || to == ST_CONNECTED || to == ST_HANGUP;
    case ST_WAITING_ANSWER:
        return to == ST_CONNECTED || to == ST_HANGUP;
    case ST_CONNECTED:
        return to == ST_HANGUP;
    case ST_HANGUP:
        return to == ST_IDLE;
    }
    return false;
}

static bool call_transition(call_state_t next)
{
    core_lock();
    call_state_t current = core.state;
    if (!call_can_transition(current, next)) {
        core_unlock();
        ESP_LOGW(TAG, "call transition ignored: %s -> %s", call_state_name(current),
                 call_state_name(next));
        return false;
    }
    core.state = next;
    core_unlock();
    ESP_LOGI(TAG, "call state %s -> %s", call_state_name(current), call_state_name(next));
    return true;
}

static void core_set_dial(dial_t dial)
{
    core_lock();
    core.last_dial = dial;
    core_unlock();
}

static bool equal_ci(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static bool starts_with_ci(const char *text, const char *prefix)
{
    while (*prefix != '\0') {
        if (*text == '\0' ||
            tolower((unsigned char)*text) != tolower((unsigned char)*prefix)) {
            return false;
        }
        text++;
        prefix++;
    }
    return true;
}

static void handle_dial_number(char *number)
{
    size_t len = strlen(number);
    while (len > 0 && (number[len - 1] == ';' || isspace((unsigned char)number[len - 1]))) {
        number[--len] = '\0';
    }
    dial_t dial = dial_parse(number);
    if (dial.mode == DIAL_PPP || dial.mode == DIAL_WAIT || dial.mode == DIAL_MATCH) {
        core_set_dial(dial);
        (void)call_transition(ST_DIALING);
    }
}

static void process_line(const char *line)
{
    if (equal_ci(line, "RING")) {
        (void)call_transition(ST_WAITING_ANSWER);
        return;
    }
    if (equal_ci(line, "ata")) {
        (void)call_transition(ST_CONNECTED);
        return;
    }
    if (starts_with_ci(line, "ATD")) {
        const char *number = line + 3;
        if (*number == 'T' || *number == 'P') {
            number++;
        }
        char buffer[64];
        size_t copy_len = strlen(number);
        if (copy_len >= sizeof(buffer)) {
            copy_len = sizeof(buffer) - 1;
        }
        memcpy(buffer, number, copy_len);
        buffer[copy_len] = '\0';
        handle_dial_number(buffer);
        return;
    }
    handle_dial_number((char *)line);
}

static void ascii_feed(uint8_t byte)
{
    if (byte == '\r' || byte == '\n') {
        char line[64];
        size_t len;
        core_lock();
        len = core.line_len;
        memcpy(line, core.line, len);
        line[len] = '\0';
        core.line_len = 0;
        core_unlock();
        if (len > 0) {
            process_line(line);
        }
        return;
    }
    if (byte < 0x20 || byte >= 0x7F) {
        return;
    }
    core_lock();
    if (core.line_len < sizeof(core.line) - 1) {
        core.line[core.line_len++] = (char)byte;
    }
    core_unlock();
}

static void nc_feed(uint8_t byte)
{
    static const char pattern[] = "NO CARRIER";
    bool complete = false;
    core_lock();
    if (byte == (uint8_t)pattern[core.nc_idx]) {
        core.nc_idx++;
        if (core.nc_idx >= sizeof(pattern) - 1) {
            core.nc_idx = 0;
            complete = true;
        }
    } else {
        core.nc_idx = (byte == (uint8_t)pattern[0]) ? 1 : 0;
    }
    core_unlock();
    if (complete && call_transition(ST_HANGUP)) {
        (void)call_transition(ST_IDLE);
    }
}

typedef struct {
    uint8_t msg[NL_MAX_CHUNKS][NL_PAYLOAD + 24];
    size_t len[NL_MAX_CHUNKS];
    uint8_t count;
    uint8_t seq;
} nl_tx_t;

static size_t nl_pack(nl_tx_t *t, const uint8_t *data, size_t n, uint8_t *out)
{
    if (t == NULL || data == NULL || out == NULL || n == 0 || n > (size_t)NL_PAYLOAD) {
        return 0;
    }
    if (t->count == 0 || t->count > NL_MAX_CHUNKS) {
        return 0;
    }
    int chunk = -1;
    for (uint8_t i = 0; i < t->count; i++) {
        if (t->len[i] == 0) {
            chunk = i;
            break;
        }
    }
    if (chunk < 0) {
        return 0;
    }
    out[0] = t->seq;
    out[1] = (uint8_t)chunk;
    out[2] = t->count;
    out[3] = (uint8_t)n;
    memcpy(out + 4, data, n);
    size_t packet_len = 4 + n;
    memcpy(t->msg[chunk], out, packet_len);
    t->len[chunk] = packet_len;
    return packet_len;
}

static uint8_t nl_rx_seq;
static bool nl_rx_active;
static uint8_t nl_rx_count;
static uint8_t nl_rx_seen[NL_MAX_CHUNKS];
static uint8_t nl_rx_buf[NL_MAX_CHUNKS][NL_PAYLOAD];
static size_t nl_rx_len[NL_MAX_CHUNKS];

static size_t nl_unpack(const uint8_t *pkt, size_t len, uint8_t *next_seq, uint8_t *out)
{
    if (pkt == NULL || next_seq == NULL || out == NULL || len < 4) {
        return 0;
    }
    uint8_t seq = pkt[0];
    uint8_t chunk = pkt[1];
    uint8_t count = pkt[2];
    uint8_t payload_len = pkt[3];
    if (count == 0 || count > NL_MAX_CHUNKS || chunk >= count || payload_len == 0 ||
        payload_len > NL_PAYLOAD || len < 4 + (size_t)payload_len) {
        return 0;
    }
    if (!nl_rx_active || nl_rx_seq != seq || nl_rx_count != count) {
        memset(nl_rx_seen, 0, sizeof(nl_rx_seen));
        memset(nl_rx_len, 0, sizeof(nl_rx_len));
        nl_rx_active = true;
        nl_rx_seq = seq;
        nl_rx_count = count;
    }
    if (nl_rx_seen[chunk]) {
        return 0;
    }
    memcpy(nl_rx_buf[chunk], pkt + 4, payload_len);
    nl_rx_len[chunk] = payload_len;
    nl_rx_seen[chunk] = 1;
    size_t written = 0;
    while (*next_seq < count && nl_rx_seen[*next_seq]) {
        memcpy(out + written, nl_rx_buf[*next_seq], nl_rx_len[*next_seq]);
        written += nl_rx_len[*next_seq];
        (*next_seq)++;
    }
    return written;
}

static uint16_t fcs16(const uint8_t *data, size_t len)
{
    uint16_t fcs = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        fcs ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            if ((fcs & 0x0001) != 0) {
                fcs = (uint16_t)((fcs >> 1) ^ 0x8408);
            } else {
                fcs = (uint16_t)(fcs >> 1);
            }
        }
    }
    return (uint16_t)(fcs ^ 0xFFFF);
}

typedef struct {
    uint8_t buf[CONFIG_NETLINK_MAX_FRAME_LEN];
    size_t len;
    bool in_frame;
    bool escaped;
    uint8_t last_outbound[CONFIG_NETLINK_MAX_FRAME_LEN * 2 + 8];
    size_t last_outbound_len;
    bool have_outbound;
} hdlc_parser_t;

static hdlc_parser_t hdlc;

static void hdlc_append_escaped(uint8_t *out, size_t *pos, uint8_t byte)
{
    if (byte == HDLC_FLAG) {
        out[(*pos)++] = HDLC_ESC;
        out[(*pos)++] = HDLC_ESC_FLAG;
    } else if (byte == HDLC_ESC) {
        out[(*pos)++] = HDLC_ESC;
        out[(*pos)++] = HDLC_ESC_ESC;
    } else {
        out[(*pos)++] = byte;
    }
}

static size_t hdlc_build_frame(uint8_t *out, size_t out_cap, const uint8_t *raw, size_t raw_len)
{
    if (out == NULL || raw == NULL || out_cap < raw_len * 2 + 6) {
        return 0;
    }
    size_t pos = 0;
    out[pos++] = HDLC_FLAG;
    for (size_t i = 0; i < raw_len; i++) {
        hdlc_append_escaped(out, &pos, raw[i]);
    }
    uint16_t fcs = fcs16(raw, raw_len);
    hdlc_append_escaped(out, &pos, (uint8_t)(fcs & 0xFF));
    hdlc_append_escaped(out, &pos, (uint8_t)((fcs >> 8) & 0xFF));
    out[pos++] = HDLC_FLAG;
    return pos;
}

static void hdlc_emit(uint16_t proto, const uint8_t *payload, size_t payload_len)
{
    uint8_t raw[CONFIG_NETLINK_MAX_FRAME_LEN];
    if (payload_len + 2 > sizeof(raw)) {
        return;
    }
    raw[0] = (uint8_t)((proto >> 8) & 0xFF);
    raw[1] = (uint8_t)(proto & 0xFF);
    memcpy(raw + 2, payload, payload_len);
    size_t built = hdlc_build_frame(hdlc.last_outbound, sizeof(hdlc.last_outbound), raw,
                                    payload_len + 2);
    if (built == 0) {
        return;
    }
    hdlc.last_outbound_len = built;
    hdlc.have_outbound = true;
    core_lock();
    core.outbound_frames++;
    core_unlock();
    if (uart_ready) {
        (void)uart_write_bytes(UART_NUM_1, hdlc.last_outbound, built);
    }
}

static void lcp_handle(uint16_t proto, const uint8_t *payload, size_t len)
{
    uint8_t code = payload[0];
    uint8_t identifier = payload[1];
    uint16_t length = (uint16_t)(((uint16_t)payload[2] << 8) | payload[3]);
    switch (code) {
    case 1: {
        ESP_LOGI(TAG, "LCP Configure-Request id=%u len=%u options=%u bytes", (unsigned)identifier,
                 (unsigned)length, (unsigned)(len > 4 ? len - 4 : 0));
        uint8_t ack[CONFIG_NETLINK_MAX_FRAME_LEN];
        if (len > sizeof(ack)) {
            return;
        }
        ack[0] = 2;
        ack[1] = identifier;
        ack[2] = (uint8_t)((length >> 8) & 0xFF);
        ack[3] = (uint8_t)(length & 0xFF);
        if (len > 4) {
            memcpy(ack + 4, payload + 4, len - 4);
        }
        hdlc_emit(proto, ack, len);
        break;
    }
    case 2:
        ESP_LOGI(TAG, "LCP Configure-Ack id=%u len=%u", (unsigned)identifier, (unsigned)length);
        break;
    case 3:
        ESP_LOGI(TAG, "LCP Configure-Nak id=%u len=%u", (unsigned)identifier, (unsigned)length);
        break;
    case 4:
        ESP_LOGI(TAG, "LCP Configure-Reject id=%u len=%u", (unsigned)identifier, (unsigned)length);
        break;
    case 5: {
        ESP_LOGI(TAG, "LCP Terminate-Request id=%u len=%u", (unsigned)identifier, (unsigned)length);
        uint8_t ack[4] = {6, identifier, 0, 4};
        hdlc_emit(proto, ack, sizeof(ack));
        break;
    }
    case 6:
        ESP_LOGI(TAG, "LCP Terminate-Ack id=%u len=%u", (unsigned)identifier, (unsigned)length);
        break;
    case 7:
        ESP_LOGI(TAG, "LCP Code-Reject id=%u len=%u", (unsigned)identifier, (unsigned)length);
        break;
    default:
        ESP_LOGW(TAG, "LCP unknown code=%u id=%u len=%u", (unsigned)code, (unsigned)identifier,
                 (unsigned)length);
        break;
    }
}

static void ipcp_handle(const uint8_t *payload, size_t len)
{
    uint8_t code = payload[0];
    uint8_t identifier = payload[1];
    if (code != 1 || len < 4) {
        ESP_LOGI(TAG, "IPCP code=%u id=%u len=%u", (unsigned)code, (unsigned)identifier,
                 (unsigned)len);
        return;
    }
    ESP_LOGI(TAG, "IPCP Configure-Request id=%u", (unsigned)identifier);
    size_t pos = 4;
    while (pos + 2 <= len) {
        uint8_t type = payload[pos];
        uint8_t option_len = payload[pos + 1];
        if (option_len < 2 || pos + option_len > len) {
            ESP_LOGW(TAG, "IPCP malformed option type=0x%02X len=%u", (unsigned)type,
                     (unsigned)option_len);
            break;
        }
        if (type == 0x03 && option_len == 6) {
            ESP_LOGI(TAG, "IPCP option 0x03 IP address %u.%u.%u.%u", (unsigned)payload[pos + 2],
                     (unsigned)payload[pos + 3], (unsigned)payload[pos + 4],
                     (unsigned)payload[pos + 5]);
        } else if (type == 0x01) {
            ESP_LOGI(TAG, "IPCP option 0x01 address len=%u", (unsigned)option_len);
        } else {
            ESP_LOGI(TAG, "IPCP option type=0x%02X len=%u", (unsigned)type, (unsigned)option_len);
        }
        pos += option_len;
    }
}

static void hdlc_handle_frame(const uint8_t *data, size_t len)
{
    if (len < 4) {
        core_lock();
        core.frames_bad++;
        core_unlock();
        ESP_LOGW(TAG, "HDLC frame too short: %u bytes", (unsigned)len);
        return;
    }
    uint16_t received = (uint16_t)((uint16_t)data[len - 2] | ((uint16_t)data[len - 1] << 8));
    if (fcs16(data, len - 2) != received) {
        core_lock();
        core.frames_bad++;
        core_unlock();
        ESP_LOGW(TAG, "HDLC FCS failure");
        return;
    }
    core_lock();
    core.frames_ok++;
    core.ppp_packets++;
    core_unlock();
    uint16_t proto = (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
    const uint8_t *payload = data + 2;
    size_t payload_len = len - 4;
    if (proto == PPP_IPCP) {
        if (payload_len >= 4) {
            ipcp_handle(payload, payload_len);
        } else {
            ESP_LOGW(TAG, "IPCP frame too short: %u bytes", (unsigned)payload_len);
        }
    } else if ((proto == PPP_LCP || proto == PPP_LCP_ALT) && payload_len >= 4 &&
               (uint16_t)(((uint16_t)payload[2] << 8) | payload[3]) == (uint16_t)payload_len) {
        lcp_handle(proto, payload, payload_len);
    } else if (proto == PPP_LCP) {
        ESP_LOGI(TAG, "IP packet: %u bytes (no forwarding)", (unsigned)payload_len);
    } else {
        ESP_LOGI(TAG, "PPP unknown protocol 0x%04X: %u bytes", (unsigned)proto,
                 (unsigned)payload_len);
    }
}

static void hdlc_feed(uint8_t byte)
{
    if (byte == HDLC_FLAG) {
        if (hdlc.in_frame && hdlc.len > 0) {
            hdlc_handle_frame(hdlc.buf, hdlc.len);
        }
        hdlc.len = 0;
        hdlc.in_frame = true;
        hdlc.escaped = false;
        return;
    }
    if (!hdlc.in_frame) {
        return;
    }
    if (hdlc.escaped) {
        hdlc.escaped = false;
        if (byte == HDLC_ESC_FLAG) {
            byte = HDLC_FLAG;
        } else if (byte == HDLC_ESC_ESC) {
            byte = HDLC_ESC;
        } else {
            hdlc.len = 0;
            hdlc.in_frame = false;
            core_lock();
            core.frames_bad++;
            core_unlock();
            ESP_LOGW(TAG, "HDLC invalid escape 0x%02X", (unsigned)byte);
            return;
        }
    } else if (byte == HDLC_ESC) {
        hdlc.escaped = true;
        return;
    }
    if (hdlc.len >= sizeof(hdlc.buf)) {
        hdlc.len = 0;
        hdlc.in_frame = false;
        core_lock();
        core.frames_bad++;
        core_unlock();
        ESP_LOGW(TAG, "HDLC frame overflow");
        return;
    }
    hdlc.buf[hdlc.len++] = byte;
}

static bool test_nl_roundtrip(void)
{
    uint8_t pattern[300];
    for (size_t i = 0; i < sizeof(pattern); i++) {
        pattern[i] = (uint8_t)i;
    }
    nl_tx_t tx;
    memset(&tx, 0, sizeof(tx));
    tx.count = 3;
    tx.seq = 42;
    uint8_t pkt0[1024];
    uint8_t pkt1[1024];
    uint8_t pkt2[1024];
    size_t len0 = nl_pack(&tx, pattern, 128, pkt0);
    size_t len1 = nl_pack(&tx, pattern + 128, 128, pkt1);
    size_t len2 = nl_pack(&tx, pattern + 256, 44, pkt2);
    if (len0 == 0 || len1 == 0 || len2 == 0) {
        return false;
    }
    uint8_t received[300];
    memset(received, 0, sizeof(received));
    uint8_t next_seq = 0;
    size_t total = 0;
    total += nl_unpack(pkt2, len2, &next_seq, received + total);
    total += nl_unpack(pkt0, len0, &next_seq, received + total);
    total += nl_unpack(pkt1, len1, &next_seq, received + total);
    total += nl_unpack(pkt0, len0, &next_seq, received + total);
    return total == sizeof(received) && next_seq == 3 && memcmp(received, pattern, sizeof(pattern)) == 0;
}

static bool test_dial_parse(void)
{
    dial_t dial = dial_parse("123456");
    if (dial.mode != DIAL_PPP) {
        return false;
    }
    dial = dial_parse("#012#");
    if (dial.mode != DIAL_WAIT || strcmp(dial.game, "12") != 0 || !dial.ring) {
        return false;
    }
    dial = dial_parse("#N34#");
    if (dial.mode != DIAL_MATCH || strcmp(dial.game, "34") != 0 || !dial.ring) {
        return false;
    }
    if (dial_parse("").mode != DIAL_IGNORE || dial_parse("0").mode != DIAL_IGNORE ||
        dial_parse("00123").mode != DIAL_IGNORE) {
        return false;
    }
    if (dial_parse("12a").mode != DIAL_UNSUPPORTED || dial_parse("#123#").mode != DIAL_UNSUPPORTED) {
        return false;
    }
    return true;
}

static bool test_hdlc_lcp(void)
{
    static const uint8_t options[] = {0x01, 0x03, 0x05, 0xDC, 0x02, 0x02, 0x03};
    uint8_t raw[32];
    raw[0] = (uint8_t)(PPP_LCP >> 8);
    raw[1] = (uint8_t)(PPP_LCP & 0xFF);
    raw[2] = 1;
    raw[3] = 0x42;
    raw[4] = 0;
    raw[5] = (uint8_t)(4 + sizeof(options));
    memcpy(raw + 6, options, sizeof(options));
    uint8_t frame[64];
    size_t frame_len = hdlc_build_frame(frame, sizeof(frame), raw, 6 + sizeof(options));
    if (frame_len == 0) {
        return false;
    }
    hdlc.have_outbound = false;
    hdlc.last_outbound_len = 0;
    for (size_t i = 0; i < frame_len; i++) {
        hdlc_feed(frame[i]);
    }
    if (!hdlc.have_outbound || hdlc.last_outbound_len < 4) {
        return false;
    }
    uint8_t decoded[64];
    size_t decoded_len = 0;
    bool escaped = false;
    for (size_t i = 1; i + 1 < hdlc.last_outbound_len; i++) {
        uint8_t byte = hdlc.last_outbound[i];
        if (escaped) {
            if (byte == HDLC_ESC_FLAG) {
                byte = HDLC_FLAG;
            } else if (byte == HDLC_ESC_ESC) {
                byte = HDLC_ESC;
            } else {
                return false;
            }
            escaped = false;
        } else if (byte == HDLC_ESC) {
            escaped = true;
            continue;
        }
        if (decoded_len >= sizeof(decoded)) {
            return false;
        }
        decoded[decoded_len++] = byte;
    }
    if (escaped || decoded_len < 6) {
        return false;
    }
    uint16_t received = (uint16_t)((uint16_t)decoded[decoded_len - 2] |
                                   ((uint16_t)decoded[decoded_len - 1] << 8));
    if (fcs16(decoded, decoded_len - 2) != received) {
        return false;
    }
    if (decoded[0] != (uint8_t)(PPP_LCP >> 8) || decoded[1] != (uint8_t)(PPP_LCP & 0xFF) ||
        decoded[2] != 2 || decoded[3] != 0x42) {
        return false;
    }
    if ((uint16_t)(((uint16_t)decoded[4] << 8) | decoded[5]) != 4 + (uint16_t)sizeof(options)) {
        return false;
    }
    return memcmp(decoded + 6, options, sizeof(options)) == 0;
}

static void run_self_tests(void)
{
    if (!test_nl_roundtrip()) {
        ESP_LOGI(TAG, "self-test FAIL: nl pack/unpack");
        return;
    }
    if (!test_dial_parse()) {
        ESP_LOGI(TAG, "self-test FAIL: dial_parse");
        return;
    }
    if (!test_hdlc_lcp()) {
        ESP_LOGI(TAG, "self-test FAIL: hdlc LCP ack");
        return;
    }
    ESP_LOGI(TAG, "self-test PASS");
}

static void uart_task(void *arg)
{
    (void)arg;
    uint8_t buf[128];
    for (;;) {
        int n = uart_read_bytes(UART_NUM_1, buf, sizeof(buf), pdMS_TO_TICKS(100));
        if (n > 0) {
            for (int i = 0; i < n; i++) {
                nc_feed(buf[i]);
                ascii_feed(buf[i]);
                hdlc_feed(buf[i]);
            }
        }
    }
}

static void heartbeat_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_NETLINK_HEARTBEAT_S * 1000));
        core_lock();
        call_state_t state = core.state;
        uint32_t frames_ok = core.frames_ok;
        uint32_t frames_bad = core.frames_bad;
        uint32_t ppp_packets = core.ppp_packets;
        uint32_t outbound = core.outbound_frames;
        core_unlock();
        ESP_LOGI(TAG, "heartbeat state=%s frames_ok=%u frames_bad=%u ppp_packets=%u outbound=%u uptime=%lld s",
                 call_state_name(state), (unsigned)frames_ok, (unsigned)frames_bad,
                 (unsigned)ppp_packets, (unsigned)outbound,
                 (long long)(esp_timer_get_time() / 1000000));
    }
}

void app_main(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_NETLINK_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_NETLINK_UART_TX_GPIO,
                                 CONFIG_NETLINK_UART_RX_GPIO, UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    uart_ready = true;
    core_mutex = xSemaphoreCreateMutex();
    ESP_LOGI(TAG, "NetLink core ready: TX GPIO %d, RX GPIO %d, %d baud, max frame %d bytes",
             CONFIG_NETLINK_UART_TX_GPIO, CONFIG_NETLINK_UART_RX_GPIO, CONFIG_NETLINK_UART_BAUD,
             CONFIG_NETLINK_MAX_FRAME_LEN);
    run_self_tests();
    xTaskCreate(uart_task, "uart_task", 8192, NULL, 5, NULL);
    xTaskCreate(heartbeat_task, "heartbeat_task", 4096, NULL, 5, NULL);
}
