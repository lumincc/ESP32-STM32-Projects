#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/poll.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

#include "lwip/ip4_addr.h"

static const char *TAG = "wifi-nat-dns";

#define DNS_BUFFER_SIZE 512
#define DNS_POLL_TIMEOUT_MS 500
#define RECONNECT_DELAY_US (2ULL * 1000ULL * 1000ULL)
#define HEARTBEAT_PERIOD_MS 10000

typedef struct {
    bool sta_connected;
    struct in_addr sta_ip;
    bool upstream_dns_valid;
    struct in_addr upstream_dns;
    uint16_t ap_client_count;
    uint32_t dns_queries;
    uint32_t dns_forwarded;
    uint32_t dns_failed;
} net_state_t;

static net_state_t s_state;
static SemaphoreHandle_t s_state_mutex;
static esp_netif_t *s_ap_netif;
static esp_netif_t *s_sta_netif;
static esp_timer_handle_t s_reconnect_timer;
static bool s_sta_enabled;

static net_state_t state_snapshot(void)
{
    net_state_t snapshot;
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    snapshot = s_state;
    xSemaphoreGive(s_state_mutex);
    return snapshot;
}

static void count_dns_query(void)
{
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    s_state.dns_queries++;
    xSemaphoreGive(s_state_mutex);
}

static void count_dns_forwarded(void)
{
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    s_state.dns_forwarded++;
    xSemaphoreGive(s_state_mutex);
}

static void count_dns_failed(void)
{
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    s_state.dns_failed++;
    xSemaphoreGive(s_state_mutex);
}

static void set_ap_client_count(uint16_t count)
{
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    s_state.ap_client_count = count;
    xSemaphoreGive(s_state_mutex);
}

static void reconnect_timer_callback(void *arg)
{
    (void)arg;
    if (s_sta_enabled) {
        esp_wifi_connect();
    }
}

static void copy_config_string(uint8_t *dst, size_t dst_size, const char *src)
{
    size_t len = strlen(src);
    if (len >= dst_size) {
        len = dst_size - 1;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        if (s_sta_enabled) {
            esp_wifi_connect();
        }
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xSemaphoreTake(s_state_mutex, portMAX_DELAY);
        s_state.sta_connected = false;
        memset(&s_state.sta_ip, 0, sizeof(s_state.sta_ip));
        s_state.upstream_dns_valid = false;
        memset(&s_state.upstream_dns, 0, sizeof(s_state.upstream_dns));
        xSemaphoreGive(s_state_mutex);
        ESP_LOGW(TAG, "STA disconnected, reconnecting in 2 s");
        if (s_reconnect_timer != NULL) {
            esp_timer_stop(s_reconnect_timer);
            esp_timer_start_once(s_reconnect_timer, RECONNECT_DELAY_US);
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        xSemaphoreTake(s_state_mutex, portMAX_DELAY);
        s_state.sta_connected = true;
        s_state.sta_ip.s_addr = htonl(event->ip_info.ip.addr);
        if (CONFIG_NAT_DNS_UPSTREAM[0] != '\0') {
            struct in_addr configured;
            if (inet_pton(AF_INET, CONFIG_NAT_DNS_UPSTREAM, &configured) == 1) {
                s_state.upstream_dns = configured;
                s_state.upstream_dns_valid = true;
            } else {
                ESP_LOGW(TAG, "NAT_DNS_UPSTREAM '%s' is not an IPv4 literal, using detected DNS", CONFIG_NAT_DNS_UPSTREAM);
                s_state.upstream_dns_valid = false;
            }
        }
        if (!s_state.upstream_dns_valid) {
            esp_netif_dns_info_t dns_info;
            if (esp_netif_get_dns_info(s_sta_netif, ESP_NETIF_DNS_MAIN, &dns_info) == ESP_OK && dns_info.ip.type == ESP_IPADDR_TYPE_V4 && dns_info.ip.u_addr.ip4.addr != IPADDR_NONE) {
                s_state.upstream_dns.s_addr = htonl(dns_info.ip.u_addr.ip4.addr);
                s_state.upstream_dns_valid = true;
            } else {
                s_state.upstream_dns_valid = false;
                memset(&s_state.upstream_dns, 0, sizeof(s_state.upstream_dns));
            }
        }
        xSemaphoreGive(s_state_mutex);
        ESP_LOGI(TAG, "STA got IP: " IPSTR, IP2STR(&event->ip_info.ip));
    }
}

static esp_err_t wifi_init(void)
{
    s_ap_netif = esp_netif_create_default_wifi_ap();
    if (s_ap_netif == NULL) {
        ESP_LOGE(TAG, "Failed to create AP netif");
        return ESP_FAIL;
    }
    s_sta_netif = esp_netif_create_default_wifi_sta();
    if (s_sta_netif == NULL) {
        ESP_LOGE(TAG, "Failed to create STA netif");
        return ESP_FAIL;
    }

    uint32_t ap_ip = ipaddr_addr(CONFIG_NAT_DNS_AP_IP);
    if (ap_ip == IPADDR_NONE) {
        ESP_LOGE(TAG, "Invalid AP IP '%s'", CONFIG_NAT_DNS_AP_IP);
        return ESP_ERR_INVALID_ARG;
    }
    esp_netif_ip_info_t ip_info = { 0 };
    ip_info.ip.addr = ap_ip;
    ip_info.netmask.addr = ipaddr_addr("255.255.255.0");
    ip_info.gw.addr = ap_ip;
    esp_err_t err = esp_netif_set_ip_info(s_ap_netif, &ip_info);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set AP IP info: %s", esp_err_to_name(err));
        return err;
    }

    esp_timer_create_args_t timer_args = {
        .callback = reconnect_timer_callback,
        .name = "wifi_reconnect",
    };
    err = esp_timer_create(&timer_args, &s_reconnect_timer);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create reconnect timer: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register WIFI_EVENT handler: %s", esp_err_to_name(err));
        return err;
    }
    err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register IP_EVENT handler: %s", esp_err_to_name(err));
        return err;
    }

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&init_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init WiFi: %s", esp_err_to_name(err));
        return err;
    }

    wifi_config_t wifi_config = { 0 };
    copy_config_string(wifi_config.ap.ssid, sizeof(wifi_config.ap.ssid), CONFIG_NAT_DNS_AP_SSID);
    wifi_config.ap.ssid_len = strlen(CONFIG_NAT_DNS_AP_SSID);
    if (wifi_config.ap.ssid_len >= sizeof(wifi_config.ap.ssid)) {
        wifi_config.ap.ssid_len = sizeof(wifi_config.ap.ssid) - 1;
    }
    copy_config_string(wifi_config.ap.password, sizeof(wifi_config.ap.password), CONFIG_NAT_DNS_AP_PASSWORD);
    wifi_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    wifi_config.ap.max_connection = 4;
    wifi_config.ap.channel = 1;

    if (s_sta_enabled) {
        copy_config_string(wifi_config.sta.ssid, sizeof(wifi_config.sta.ssid), CONFIG_NAT_DNS_STA_SSID);
        copy_config_string(wifi_config.sta.password, sizeof(wifi_config.sta.password), CONFIG_NAT_DNS_STA_PASSWORD);
        wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    }

    err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set WiFi mode: %s", esp_err_to_name(err));
        return err;
    }
    err = esp_wifi_set_config(ESP_IF_WIFI_AP, &wifi_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set AP config: %s", esp_err_to_name(err));
        return err;
    }
    if (s_sta_enabled) {
        err = esp_wifi_set_config(ESP_IF_WIFI_STA, &wifi_config);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to set STA config: %s", esp_err_to_name(err));
            return err;
        }
    }
    err = esp_wifi_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start WiFi: %s", esp_err_to_name(err));
        return err;
    }
    err = esp_netif_dhcps_start(s_ap_netif);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start DHCP server on AP netif: %s", esp_err_to_name(err));
        return err;
    }
    return ESP_OK;
}

static void relay_one_query(int listen_fd, const uint8_t *query, ssize_t query_len, const struct sockaddr_in *client_addr)
{
    net_state_t snapshot = state_snapshot();
    if (!snapshot.upstream_dns_valid) {
        ESP_LOGW(TAG, "no upstream DNS yet, dropping query");
        count_dns_failed();
        return;
    }

    int upstream_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (upstream_fd < 0) {
        ESP_LOGE(TAG, "Failed to open upstream socket: errno %d", errno);
        count_dns_failed();
        return;
    }

    struct sockaddr_in upstream_addr = { 0 };
    upstream_addr.sin_family = AF_INET;
    upstream_addr.sin_port = htons(53);
    upstream_addr.sin_addr = snapshot.upstream_dns;

    if (sendto(upstream_fd, query, (size_t)query_len, 0, (const struct sockaddr *)&upstream_addr, sizeof(upstream_addr)) != query_len) {
        ESP_LOGE(TAG, "Failed to forward query to upstream DNS: errno %d", errno);
        close(upstream_fd);
        count_dns_failed();
        return;
    }

    struct pollfd pfd = {
        .fd = upstream_fd,
        .events = POLLIN,
    };
    int poll_ret = poll(&pfd, 1, CONFIG_NAT_DNS_TIMEOUT_MS);
    if (poll_ret <= 0 || (pfd.revents & POLLIN) == 0) {
        ESP_LOGW(TAG, "Upstream DNS response timed out");
        close(upstream_fd);
        count_dns_failed();
        return;
    }

    uint8_t response[DNS_BUFFER_SIZE];
    ssize_t response_len = recvfrom(upstream_fd, response, sizeof(response), 0, NULL, NULL);
    close(upstream_fd);
    if (response_len <= 0) {
        ESP_LOGE(TAG, "Failed to read upstream DNS response: errno %d", errno);
        count_dns_failed();
        return;
    }

    if (sendto(listen_fd, response, (size_t)response_len, 0, (const struct sockaddr *)client_addr, sizeof(*client_addr)) == response_len) {
        count_dns_forwarded();
    } else {
        ESP_LOGE(TAG, "Failed to relay DNS response to client: errno %d", errno);
        count_dns_failed();
    }
}

static void dns_relay_task(void *arg)
{
    (void)arg;
    int listen_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (listen_fd < 0) {
        ESP_LOGE(TAG, "Failed to open DNS relay socket: errno %d", errno);
        vTaskDelete(NULL);
        return;
    }
    int reuse = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in bind_addr = { 0 };
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind_addr.sin_port = htons(CONFIG_NAT_DNS_PORT);
    if (bind(listen_fd, (const struct sockaddr *)&bind_addr, sizeof(bind_addr)) != 0) {
        ESP_LOGE(TAG, "Failed to bind DNS relay on :%d: errno %d", CONFIG_NAT_DNS_PORT, errno);
        close(listen_fd);
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "DNS relay listening on UDP :%d", CONFIG_NAT_DNS_PORT);

    uint8_t query[DNS_BUFFER_SIZE];
    while (true) {
        struct pollfd pfd = {
            .fd = listen_fd,
            .events = POLLIN,
        };
        int poll_ret = poll(&pfd, 1, DNS_POLL_TIMEOUT_MS);
        if (poll_ret <= 0 || (pfd.revents & POLLIN) == 0) {
            continue;
        }
        struct sockaddr_in client_addr = { 0 };
        socklen_t client_len = sizeof(client_addr);
        ssize_t query_len = recvfrom(listen_fd, query, sizeof(query), 0, (struct sockaddr *)&client_addr, &client_len);
        if (query_len <= 0) {
            continue;
        }
        count_dns_query();
        relay_one_query(listen_fd, query, query_len, &client_addr);
    }
}

static void format_addr(char *buf, size_t buf_size, const struct in_addr *addr, bool valid)
{
    if (valid) {
        inet_ntop(AF_INET, addr, buf, (socklen_t)buf_size);
    } else {
        snprintf(buf, buf_size, "none");
    }
}

static void heartbeat_task(void *arg)
{
    (void)arg;
    while (true) {
        wifi_sta_list_t sta_list;
        memset(&sta_list, 0, sizeof(sta_list));
        if (esp_wifi_ap_get_sta_list(&sta_list) == ESP_OK) {
            set_ap_client_count((uint16_t)sta_list.num);
        }
        net_state_t snapshot = state_snapshot();
        char sta_ip[INET_ADDRSTRLEN];
        char upstream_dns[INET_ADDRSTRLEN];
        format_addr(sta_ip, sizeof(sta_ip), &snapshot.sta_ip, snapshot.sta_connected);
        format_addr(upstream_dns, sizeof(upstream_dns), &snapshot.upstream_dns, snapshot.upstream_dns_valid);
        ESP_LOGI(TAG, "STA %s IP %s upstream DNS %s AP clients %u DNS queries %lu forwarded %lu failed %lu",
                 snapshot.sta_connected ? "connected" : "disconnected",
                 sta_ip, upstream_dns,
                 (unsigned)snapshot.ap_client_count,
                 (unsigned long)snapshot.dns_queries,
                 (unsigned long)snapshot.dns_forwarded,
                 (unsigned long)snapshot.dns_failed);
        vTaskDelay(pdMS_TO_TICKS(HEARTBEAT_PERIOD_MS));
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    memset(&s_state, 0, sizeof(s_state));
    s_state_mutex = xSemaphoreCreateMutex();
    if (s_state_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create state mutex");
        return;
    }

    s_sta_enabled = CONFIG_NAT_DNS_STA_SSID[0] != '\0';
    if (!s_sta_enabled) {
        ESP_LOGW(TAG, "NAT_DNS_STA_SSID is empty, STA will not join (AP-only mode)");
    }

    ESP_ERROR_CHECK(wifi_init());

    ESP_LOGI(TAG, "WiFi NAT DNS ready: STA SSID '%s', AP SSID '%s' at %s, DNS relay :%d",
             CONFIG_NAT_DNS_STA_SSID, CONFIG_NAT_DNS_AP_SSID, CONFIG_NAT_DNS_AP_IP, CONFIG_NAT_DNS_PORT);

    xTaskCreate(dns_relay_task, "dns_relay", 4096, NULL, 5, NULL);
    xTaskCreate(heartbeat_task, "heartbeat", 4096, NULL, 5, NULL);
}
