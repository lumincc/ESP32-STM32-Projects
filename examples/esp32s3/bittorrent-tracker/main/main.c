#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "bt_tracker";

#define ANNOUNCE_PORT 6969
#define DASHBOARD_PORT 80
#define REQ_MAX 4096

typedef struct {
    uint8_t peer_id[20];
    uint8_t ip[4];
    uint16_t port;
    uint64_t uploaded;
    uint64_t downloaded;
    uint64_t left;
    int64_t last_seen_us;
} peer_t;

typedef struct {
    bool used;
    uint8_t info_hash[20];
    int peer_count;
    peer_t peers[CONFIG_BT_TRACKER_MAX_PEERS];
} torrent_t;

static torrent_t torrents[CONFIG_BT_TRACKER_MAX_TORRENTS];
static SemaphoreHandle_t db_mutex;

static bool contains_submem(const void *hay, size_t hay_len,
                            const void *needle, size_t needle_len)
{
    if (needle_len == 0 || hay_len < needle_len) return false;
    const uint8_t *h = hay;
    for (size_t i = 0; i + needle_len <= hay_len; i++) {
        if (memcmp(h + i, needle, needle_len) == 0) return true;
    }
    return false;
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Decode a percent-encoded query value into dst (cap bytes incl. NUL). */
static int url_decode(const char *src, char *dst, size_t cap)
{
    size_t out = 0;
    while (*src && *src != '&' && out + 1 < cap) {
        if (*src == '%' && hex_val(src[1]) >= 0 && hex_val(src[2]) >= 0) {
            dst[out++] = (char)((hex_val(src[1]) << 4) | hex_val(src[2]));
            src += 3;
        } else if (*src == '+') {
            dst[out++] = ' ';
            src++;
        } else {
            dst[out++] = *src++;
        }
    }
    dst[out] = '\0';
    return (int)out;
}

static const char *find_param(const char *query, const char *key)
{
    size_t klen = strlen(key);
    const char *p = query;
    while (p && *p) {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            return p + klen + 1;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
    return NULL;
}

static int parse_u64(const char *s, uint64_t *out)
{
    if (!s || !*s) return -1;
    char *end = NULL;
    unsigned long long v = strtoull(s, &end, 10);
    if (end == s) return -1;
    *out = v;
    return 0;
}

static bool parse_ip(const char *s, uint8_t ip[4])
{
    int n = 0;
    const char *p = s;
    while (n < 4) {
        char *end = NULL;
        long v = strtol(p, &end, 10);
        if (end == p || v < 0 || v > 255) return false;
        ip[n++] = (uint8_t)v;
        if (n == 4) return *end == '\0';
        if (*end != '.') return false;
        p = end + 1;
    }
    return false;
}

static int find_torrent(const uint8_t *info_hash)
{
    for (int i = 0; i < CONFIG_BT_TRACKER_MAX_TORRENTS; i++) {
        if (torrents[i].used && memcmp(torrents[i].info_hash, info_hash, 20) == 0) {
            return i;
        }
    }
    return -1;
}

static int add_torrent(const uint8_t *info_hash)
{
    for (int i = 0; i < CONFIG_BT_TRACKER_MAX_TORRENTS; i++) {
        if (!torrents[i].used) {
            torrents[i].used = true;
            memcpy(torrents[i].info_hash, info_hash, 20);
            torrents[i].peer_count = 0;
            return i;
        }
    }
    return -1;
}

static int find_peer(torrent_t *t, const uint8_t *peer_id)
{
    for (int i = 0; i < t->peer_count; i++) {
        if (memcmp(t->peers[i].peer_id, peer_id, 20) == 0) return i;
    }
    return -1;
}

static void remove_peer(torrent_t *t, const uint8_t *peer_id)
{
    int idx = find_peer(t, peer_id);
    if (idx < 0) return;
    memmove(&t->peers[idx], &t->peers[idx + 1],
            (size_t)(t->peer_count - idx - 1) * sizeof(peer_t));
    t->peer_count--;
}

typedef struct {
    uint8_t *buf;
    size_t len;
    size_t cap;
} bw_t;

static bool bw_put(bw_t *w, const void *data, size_t n)
{
    if (w->len + n > w->cap) return false;
    memcpy(w->buf + w->len, data, n);
    w->len += n;
    return true;
}

static bool bw_str(bw_t *w, const void *data, size_t n)
{
    char hdr[16];
    int h = snprintf(hdr, sizeof(hdr), "%zu:", n);
    return bw_put(w, hdr, (size_t)h) && bw_put(w, data, n);
}

static bool bw_int(bw_t *w, int64_t v)
{
    char tmp[32];
    int h = snprintf(tmp, sizeof(tmp), "i%lld" "e", (long long)v);
    return bw_put(w, tmp, (size_t)h);
}

static bool bw_key(bw_t *w, const char *key)
{
    return bw_str(w, key, strlen(key));
}

static void send_http(int sock, int status, const char *ctype,
                      const void *body, size_t body_len)
{
    char hdr[160];
    int h = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.0 %d %s\r\nContent-Type: %s\r\n"
                     "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                     status, status == 200 ? "OK" : "Bad Request", ctype,
                     body_len);
    if (h > 0) (void)write(sock, hdr, (size_t)h);
    if (body_len > 0) (void)write(sock, body, body_len);
}

static void send_bencode_error(int sock, const char *msg)
{
    uint8_t buf[256];
    bw_t w = {.buf = buf, .len = 0, .cap = sizeof(buf)};
    bw_put(&w, "d", 1);
    bw_key(&w, "failure reason");
    bw_str(&w, msg, strlen(msg));
    bw_put(&w, "e", 1);
    send_http(sock, 400, "text/plain", buf, w.len);
}

static void handle_announce(int sock, struct sockaddr_in *peer_addr)
{
    char req[REQ_MAX];
    size_t got = 0;
    struct timeval tv = {.tv_sec = 3, .tv_usec = 0};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    while (got < sizeof(req) - 1) {
        ssize_t r = read(sock, req + got, sizeof(req) - 1 - got);
        if (r <= 0) break;
        got += (size_t)r;
        if (got >= 4 && contains_submem(req, got, "\r\n\r\n", 4)) break;
    }
    req[got] = '\0';
    if (strncmp(req, "GET ", 4) != 0) {
        send_bencode_error(sock, "only GET supported");
        return;
    }
    char *q = strchr(req, '?');
    if (!q) {
        send_bencode_error(sock, "missing query string");
        return;
    }
    q++;

    char info_hash[20];
    char peer_id[20];
    char buf[64];
    const char *v;
    if (!(v = find_param(q, "info_hash")) || url_decode(v, info_hash, sizeof(info_hash)) != 20 ||
        !(v = find_param(q, "peer_id")) || url_decode(v, peer_id, sizeof(peer_id)) != 20) {
        send_bencode_error(sock, "info_hash and peer_id (20 bytes each) required");
        return;
    }
    uint64_t port_v = 0, uploaded = 0, downloaded = 0, left = 0;
    if (!(v = find_param(q, "port")) || parse_u64(v, &port_v) != 0 || port_v == 0 || port_v > 65535) {
        send_bencode_error(sock, "valid port required");
        return;
    }
    if ((v = find_param(q, "uploaded"))) (void)parse_u64(v, &uploaded);
    if ((v = find_param(q, "downloaded"))) (void)parse_u64(v, &downloaded);
    if ((v = find_param(q, "left"))) (void)parse_u64(v, &left);
    bool compact = false;
    if ((v = find_param(q, "compact")) && url_decode(v, buf, sizeof(buf)) > 0 && buf[0] == '1') {
        compact = true;
    }
    char event[16] = {0};
    if ((v = find_param(q, "event"))) (void)url_decode(v, event, sizeof(event));

    uint8_t ip[4];
    if ((v = find_param(q, "ip")) && url_decode(v, buf, sizeof(buf)) > 0 &&
        parse_ip(buf, ip)) {
        /* use the supplied address */
    } else {
        /* s_addr is stored in network byte order, so the raw bytes are
         * the dotted-quad octets in order. */
        memcpy(ip, &peer_addr->sin_addr.s_addr, 4);
    }

    xSemaphoreTake(db_mutex, portMAX_DELAY);
    int ti = find_torrent((uint8_t *)info_hash);
    if (strcmp(event, "stopped") == 0) {
        if (ti >= 0) {
            remove_peer(&torrents[ti], (uint8_t *)peer_id);
            if (torrents[ti].peer_count == 0) torrents[ti].used = false;
        }
    } else {
        if (ti < 0) ti = add_torrent((uint8_t *)info_hash);
        if (ti >= 0) {
            torrent_t *t = &torrents[ti];
            int pi = find_peer(t, (uint8_t *)peer_id);
            if (pi < 0 && t->peer_count < CONFIG_BT_TRACKER_MAX_PEERS) {
                pi = t->peer_count++;
            }
            if (pi >= 0) {
                peer_t *p = &t->peers[pi];
                memcpy(p->peer_id, peer_id, 20);
                memcpy(p->ip, ip, 4);
                p->port = (uint16_t)port_v;
                p->uploaded = uploaded;
                p->downloaded = downloaded;
                p->left = left;
                p->last_seen_us = esp_timer_get_time();
            }
        }
    }

    /* Build the response under the lock so counts match the snapshot. */
    size_t worst = 64 + (size_t)CONFIG_BT_TRACKER_MAX_PEERS * (compact ? 16 : 96);
    uint8_t *resp = malloc(worst);
    if (!resp) {
        xSemaphoreGive(db_mutex);
        send_bencode_error(sock, "tracker out of memory");
        return;
    }
    bw_t w = {.buf = resp, .len = 0, .cap = worst};
    int complete = 0, incomplete = 0;
    if (ti >= 0) {
        for (int i = 0; i < torrents[ti].peer_count; i++) {
            if (torrents[ti].peers[i].left == 0) complete++;
            else incomplete++;
        }
    }
    bool ok = bw_put(&w, "d", 1);
    ok = ok && bw_key(&w, "complete") && bw_int(&w, complete);
    ok = ok && bw_key(&w, "incomplete") && bw_int(&w, incomplete);
    ok = ok && bw_key(&w, "interval") && bw_int(&w, CONFIG_BT_TRACKER_INTERVAL);
    ok = ok && bw_key(&w, "peers");
    if (ti >= 0 && compact) {
        uint8_t tmp[6 * CONFIG_BT_TRACKER_MAX_PEERS];
        size_t tn = 0;
        for (int i = 0; i < torrents[ti].peer_count; i++) {
            if (memcmp(torrents[ti].peers[i].peer_id, peer_id, 20) == 0) continue;
            memcpy(tmp + tn, torrents[ti].peers[i].ip, 4);
            tmp[tn + 4] = (uint8_t)(torrents[ti].peers[i].port >> 8);
            tmp[tn + 5] = (uint8_t)(torrents[ti].peers[i].port & 0xFF);
            tn += 6;
        }
        ok = ok && bw_str(&w, tmp, tn);
    } else if (ti >= 0) {
        ok = ok && bw_put(&w, "l", 1);
        for (int i = 0; i < torrents[ti].peer_count; i++) {
            if (memcmp(torrents[ti].peers[i].peer_id, peer_id, 20) == 0) continue;
            peer_t *p = &torrents[ti].peers[i];
            char ipstr[16];
            snprintf(ipstr, sizeof(ipstr), "%u.%u.%u.%u", p->ip[0], p->ip[1],
                     p->ip[2], p->ip[3]);
            ok = ok && bw_put(&w, "d", 1);
            ok = ok && bw_key(&w, "ip") && bw_str(&w, ipstr, strlen(ipstr));
            ok = ok && bw_key(&w, "peer id") && bw_str(&w, p->peer_id, 20);
            ok = ok && bw_key(&w, "port") && bw_int(&w, p->port);
            ok = ok && bw_put(&w, "e", 1);
        }
        ok = ok && bw_put(&w, "e", 1);
    } else {
        ok = ok && bw_str(&w, "", 0);
    }
    ok = ok && bw_put(&w, "e", 1);
    xSemaphoreGive(db_mutex);
    if (!ok) {
        free(resp);
        send_bencode_error(sock, "response build failed");
        return;
    }
    ESP_LOGI(TAG, "announce info_hash=%02x%02x.. port=%llu event=%s peers=%d",
             (unsigned char)info_hash[0], (unsigned char)info_hash[1],
             (unsigned long long)port_v, event,
             ti >= 0 ? torrents[ti].peer_count : 0);
    send_http(sock, 200, "text/plain", resp, w.len);
    free(resp);
}

static void announce_task(void *param)
{
    (void)param;
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls < 0) {
        ESP_LOGE(TAG, "announce socket failed");
        return;
    }
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = INADDR_ANY,
        .sin_port = htons(ANNOUNCE_PORT),
    };
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (bind(ls, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
        listen(ls, 4) != 0) {
        ESP_LOGE(TAG, "announce bind/listen failed errno=%d", errno);
        close(ls);
        return;
    }
    ESP_LOGI(TAG, "announce listening on port %d", ANNOUNCE_PORT);
    while (1) {
        struct sockaddr_in peer_addr;
        socklen_t alen = sizeof(peer_addr);
        int c = accept(ls, (struct sockaddr *)&peer_addr, &alen);
        if (c < 0) continue;
        handle_announce(c, &peer_addr);
        close(c);
    }
}

static void hex_dump(const uint8_t *data, int n, char *out, size_t cap)
{
    size_t off = 0;
    for (int i = 0; i < n && off + 3 < cap; i++) {
        off += (size_t)snprintf(out + off, cap - off, "%02x", data[i]);
    }
    out[off] = '\0';
}

static void dashboard_task(void *param)
{
    (void)param;
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls < 0) {
        ESP_LOGE(TAG, "dashboard socket failed");
        return;
    }
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = INADDR_ANY,
        .sin_port = htons(DASHBOARD_PORT),
    };
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (bind(ls, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
        listen(ls, 4) != 0) {
        ESP_LOGE(TAG, "dashboard bind/listen failed errno=%d", errno);
        close(ls);
        return;
    }
    ESP_LOGI(TAG, "dashboard listening on port %d", DASHBOARD_PORT);
    while (1) {
        int c = accept(ls, NULL, NULL);
        if (c < 0) continue;
        char req[256];
        struct timeval tv = {.tv_sec = 3, .tv_usec = 0};
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        (void)read(c, req, sizeof(req) - 1);
        req[sizeof(req) - 1] = '\0';

        char *page = malloc(16384);
        if (!page) {
            close(c);
            continue;
        }
        int off = snprintf(page, 16384,
                           "<!doctype html><html><head><meta charset=utf-8>"
                           "<title>BitTorrent Tracker</title></head><body>"
                           "<h1>BitTorrent Tracker</h1>"
                           "<p>Announce: http://&lt;device-ip&gt;:%d/announce</p>"
                           "<table border=1><tr><th>info_hash</th>"
                           "<th>seeders</th><th>leechers</th><th>peers</th></tr>",
                           ANNOUNCE_PORT);
        xSemaphoreTake(db_mutex, portMAX_DELAY);
        int64_t now = esp_timer_get_time();
        for (int i = 0; i < CONFIG_BT_TRACKER_MAX_TORRENTS && off < 16000; i++) {
            if (!torrents[i].used) continue;
            int comp = 0, inc = 0;
            for (int j = 0; j < torrents[i].peer_count; j++) {
                if (torrents[i].peers[j].left == 0) comp++;
                else inc++;
            }
            char hex[41];
            hex_dump(torrents[i].info_hash, 20, hex, sizeof(hex));
            off += snprintf(page + off, 16384 - off,
                            "<tr><td>%s</td><td>%d</td><td>%d</td><td>%d</td></tr>",
                            hex, comp, inc, torrents[i].peer_count);
        }
        off += snprintf(page + off, 16384 - off,
                        "</table><h2>Peers</h2><table border=1>"
                        "<tr><th>info_hash</th><th>peer_id</th><th>IP</th>"
                        "<th>port</th><th>left</th><th>up</th><th>down</th>"
                        "<th>age (s)</th></tr>");
        for (int i = 0; i < CONFIG_BT_TRACKER_MAX_TORRENTS && off < 16000; i++) {
            if (!torrents[i].used) continue;
            char hex[41];
            hex_dump(torrents[i].info_hash, 20, hex, sizeof(hex));
            for (int j = 0; j < torrents[i].peer_count && off < 16000; j++) {
                peer_t *p = &torrents[i].peers[j];
                char phex[41];
                hex_dump(p->peer_id, 20, phex, sizeof(phex));
                off += snprintf(page + off, 16384 - off,
                                "<tr><td>%s</td><td>%s</td>"
                                "<td>%u.%u.%u.%u</td><td>%u</td>"
                                "<td>%llu</td><td>%llu</td><td>%llu</td>"
                                "<td>%lld</td></tr>",
                                hex, phex, p->ip[0], p->ip[1], p->ip[2], p->ip[3],
                                (unsigned)p->port, (unsigned long long)p->left,
                                (unsigned long long)p->uploaded,
                                (unsigned long long)p->downloaded,
                                (long long)((now - p->last_seen_us) / 1000000));
            }
        }
        xSemaphoreGive(db_mutex);
        off += snprintf(page + off, 16384 - off, "</table></body></html>");
        send_http(c, 200, "text/html", page, (size_t)off);
        free(page);
        close(c);
    }
}

static void expire_task(void *param)
{
    (void)param;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(30000));
        int64_t now = esp_timer_get_time();
        int64_t ttl_us = (int64_t)CONFIG_BT_TRACKER_PEER_TTL_S * 1000000;
        xSemaphoreTake(db_mutex, portMAX_DELAY);
        for (int i = 0; i < CONFIG_BT_TRACKER_MAX_TORRENTS; i++) {
            if (!torrents[i].used) continue;
            int j = 0;
            while (j < torrents[i].peer_count) {
                if (now - torrents[i].peers[j].last_seen_us > ttl_us) {
                    memmove(&torrents[i].peers[j], &torrents[i].peers[j + 1],
                            (size_t)(torrents[i].peer_count - j - 1) * sizeof(peer_t));
                    torrents[i].peer_count--;
                } else {
                    j++;
                }
            }
            if (torrents[i].peer_count == 0) torrents[i].used = false;
        }
        xSemaphoreGive(db_mutex);
    }
}

static bool wifi_connected = false;

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id,
                               void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGW(TAG, "WiFi disconnected, retrying");
        wifi_connected = false;
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "got IP " IPSTR, IP2STR(&e->ip_info.ip));
        wifi_connected = true;
    }
}

void app_main(void)
{
    db_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                              wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                              wifi_event_handler, NULL));

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));
    esp_netif_inherent_config_t sta_cfg =
        ESP_NETIF_INHERENT_DEFAULT_WIFI_STA();
    esp_netif_create_wifi(WIFI_IF_STA, &sta_cfg);
    wifi_config_t cfg = {
        .sta = {
            .ssid = CONFIG_BT_TRACKER_WIFI_SSID,
            .password = CONFIG_BT_TRACKER_WIFI_PASSWORD,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_connect());

    int waited = 0;
    while (!wifi_connected && waited < 20000) {
        vTaskDelay(pdMS_TO_TICKS(200));
        waited += 200;
    }
    if (!wifi_connected) {
        ESP_LOGW(TAG, "WiFi not up yet; servers start anyway");
    }
    xTaskCreate(announce_task, "announce", 8192, NULL, 5, NULL);
    xTaskCreate(dashboard_task, "dashboard", 8192, NULL, 5, NULL);
    xTaskCreate(expire_task, "expire", 4096, NULL, 3, NULL);
    ESP_LOGI(TAG, "bittorrent-tracker ready");
}
