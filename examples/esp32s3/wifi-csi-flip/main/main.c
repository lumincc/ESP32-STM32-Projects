#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/ip4_addr.h"
#include "nvs_flash.h"
#include "ping/ping_sock.h"
#include "sdkconfig.h"

static const char *TAG = "csi_flip";

#define CSI_SIGN_PAIRS 8
#define RECONNECT_DELAY_US 2000000
#define WAIT_POLL_MS 500
#define PING_TIMEOUT_MS 1000
#define PING_PAYLOAD_LEN 32
#define PING_END_BIT BIT0

typedef struct {
    bool collecting;
    bool have_prev;
    uint32_t samples;
    uint32_t flips;
    int8_t last_sign[CSI_SIGN_PAIRS];
    bool connected;
    esp_ip4_addr_t gateway;
} csi_state_t;

static SemaphoreHandle_t s_state_mutex;
static csi_state_t s_state;
static esp_timer_handle_t s_reconnect_timer;
static EventGroupHandle_t s_ping_end_group;

static void csi_callback(void *ctx, wifi_csi_info_t *data)
{
    (void)ctx;
    if (data == NULL || data->buf == NULL || data->len < CSI_SIGN_PAIRS * 2) {
        return;
    }

    int8_t signs[CSI_SIGN_PAIRS];
    for (int i = 0; i < CSI_SIGN_PAIRS; i++) {
        signs[i] = (data->buf[2 * i] > 0) ? 1 : 0;
    }

    if (xSemaphoreTake(s_state_mutex, 0) != pdTRUE) {
        return;
    }
    if (!s_state.collecting) {
        xSemaphoreGive(s_state_mutex);
        return;
    }
    if (s_state.have_prev) {
        for (int i = 0; i < CSI_SIGN_PAIRS; i++) {
            if (signs[i] != s_state.last_sign[i]) {
                s_state.flips++;
            }
        }
    }
    memcpy(s_state.last_sign, signs, sizeof(signs));
    s_state.have_prev = true;
    s_state.samples++;
    xSemaphoreGive(s_state_mutex);
}

static void reconnect_timer_cb(void *arg)
{
    (void)arg;
    esp_wifi_connect();
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        if (xSemaphoreTake(s_state_mutex, 0) == pdTRUE) {
            s_state.connected = false;
            xSemaphoreGive(s_state_mutex);
        }
        esp_timer_start_once(s_reconnect_timer, RECONNECT_DELAY_US);
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        if (xSemaphoreTake(s_state_mutex, 0) == pdTRUE) {
            s_state.gateway = event->ip_info.gw;
            s_state.connected = true;
            xSemaphoreGive(s_state_mutex);
        }
        ESP_LOGI(TAG, "Connected, gateway " IPSTR, IP2STR(&event->ip_info.gw));
    }
}

static void ping_on_success(esp_ping_handle_t hdl, void *args)
{
    (void)args;
    uint32_t timegap_ms = 0;
    uint16_t seqno = 0;
    esp_ping_get_profile(hdl, ESP_PING_PROF_SEQNO, &seqno, sizeof(seqno));
    esp_ping_get_profile(hdl, ESP_PING_PROF_TIMEGAP, &timegap_ms, sizeof(timegap_ms));
    ESP_LOGI(TAG, "ping seq=%u rtt=%" PRIu32 " ms", seqno, timegap_ms);
}

static void ping_on_timeout(esp_ping_handle_t hdl, void *args)
{
    (void)args;
    uint16_t seqno = 0;
    esp_ping_get_profile(hdl, ESP_PING_PROF_SEQNO, &seqno, sizeof(seqno));
    ESP_LOGW(TAG, "ping seq=%u timeout", seqno);
}

static void ping_on_end(esp_ping_handle_t hdl, void *args)
{
    (void)hdl;
    EventGroupHandle_t group = (EventGroupHandle_t)args;
    xEventGroupSetBits(group, PING_END_BIT);
}

static void setup_csi(void)
{
    esp_wifi_set_csi_rx_cb(csi_callback, NULL);
    wifi_csi_config_t csi_config = {
        .lltf_en = true,
        .htltf_en = true,
        .stbc_htltf2_en = true,
        .ltf_merge_en = true,
        .channel_filter_en = true,
    };
    esp_err_t err = esp_wifi_set_csi_config(&csi_config);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_wifi_set_csi_config failed: %s", esp_err_to_name(err));
        return;
    }
    err = esp_wifi_set_csi(true);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_wifi_set_csi failed: %s", esp_err_to_name(err));
    }
}

static void wifi_init(void)
{
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL));

    const esp_timer_create_args_t timer_args = {
        .callback = reconnect_timer_cb,
        .name = "wifi_reconnect",
    };
    ESP_ERROR_CHECK(esp_timer_create(&timer_args, &s_reconnect_timer));

    wifi_config_t sta_config = {0};
    strncpy((char *)sta_config.sta.ssid, CONFIG_CSI_FLIP_SSID, sizeof(sta_config.sta.ssid) - 1);
    strncpy((char *)sta_config.sta.password, CONFIG_CSI_FLIP_PASSWORD, sizeof(sta_config.sta.password) - 1);
    sta_config.sta.threshold.authmode = CONFIG_CSI_FLIP_PASSWORD[0] != '\0' ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    setup_csi();
}

static bool wait_connected(void)
{
    while (true) {
        bool connected = false;
        xSemaphoreTake(s_state_mutex, portMAX_DELAY);
        connected = s_state.connected;
        xSemaphoreGive(s_state_mutex);
        if (connected) {
            return true;
        }
        ESP_LOGI(TAG, "Waiting for Wi-Fi connection...");
        vTaskDelay(pdMS_TO_TICKS(WAIT_POLL_MS));
    }
}

static esp_ip4_addr_t get_gateway(void)
{
    esp_ip4_addr_t gateway = {0};
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    gateway = s_state.gateway;
    xSemaphoreGive(s_state_mutex);
    return gateway;
}

static void run_ping_session(esp_ip4_addr_t gateway, int64_t deadline_us)
{
    esp_ping_config_t ping_config = ESP_PING_DEFAULT_CONFIG();
    ping_config.count = CONFIG_CSI_FLIP_PING_COUNT;
    ping_config.interval_ms = CONFIG_CSI_FLIP_PING_INTERVAL_MS;
    ping_config.timeout_ms = PING_TIMEOUT_MS;
    ping_config.data_size = PING_PAYLOAD_LEN;
    ping_config.target_addr.u_addr.ip4.addr = gateway.addr;

    esp_ping_callbacks_t cbs = {
        .cb_args = s_ping_end_group,
        .on_ping_success = ping_on_success,
        .on_ping_timeout = ping_on_timeout,
        .on_ping_end = ping_on_end,
    };

    esp_ping_handle_t hdl = NULL;
    if (esp_ping_new_session(&ping_config, &cbs, &hdl) != ESP_OK) {
        ESP_LOGW(TAG, "Ping session create failed");
        return;
    }
    xEventGroupClearBits(s_ping_end_group, PING_END_BIT);
    if (esp_ping_start(hdl) != ESP_OK) {
        esp_ping_delete_session(hdl);
        return;
    }

    int64_t remaining_us = deadline_us - esp_timer_get_time();
    uint32_t wait_ms = remaining_us > 0 ? (uint32_t)(remaining_us / 1000) : 0;
    xEventGroupWaitBits(s_ping_end_group, PING_END_BIT, pdTRUE, pdTRUE, pdMS_TO_TICKS(wait_ms));
    esp_ping_delete_session(hdl);
}

static void collection_task(void *param)
{
    (void)param;

    if (CONFIG_CSI_FLIP_SSID[0] == '\0') {
        ESP_LOGW(TAG, "CSI_FLIP_SSID is empty; idle without joining a network");
        while (true) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

    wait_connected();

    while (true) {
        int64_t window_start_us = 0;
        xSemaphoreTake(s_state_mutex, portMAX_DELAY);
        s_state.collecting = true;
        s_state.have_prev = false;
        s_state.samples = 0;
        s_state.flips = 0;
        window_start_us = esp_timer_get_time();
        xSemaphoreGive(s_state_mutex);
        int64_t deadline_us = window_start_us + (int64_t)CONFIG_CSI_FLIP_WINDOW_S * 1000000;

        esp_ip4_addr_t gateway = get_gateway();
        while (esp_timer_get_time() < deadline_us) {
            run_ping_session(gateway, deadline_us);
            if (esp_timer_get_time() < deadline_us) {
                vTaskDelay(pdMS_TO_TICKS(100));
            }
        }

        uint32_t samples = 0;
        uint32_t flips = 0;
        xSemaphoreTake(s_state_mutex, portMAX_DELAY);
        s_state.collecting = false;
        samples = s_state.samples;
        flips = s_state.flips;
        xSemaphoreGive(s_state_mutex);

        float flip_rate = samples > 0 ? (float)flips / ((float)samples * (float)CSI_SIGN_PAIRS) : 0.0f;
        ESP_LOGI(TAG, "CSI report: window=%us samples=%u flips=%u flip_rate=%.4f (flips per sample, 0..1 normalized: flips / (samples * 8))",
                 CONFIG_CSI_FLIP_WINDOW_S, samples, flips, (double)flip_rate);
        if (flip_rate < 0.05f) {
            ESP_LOGI(TAG, "Verdict: signal stable");
        } else {
            ESP_LOGI(TAG, "Verdict: signal flipping detected");
        }
    }
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    } else {
        ESP_ERROR_CHECK(err);
    }

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    s_state_mutex = xSemaphoreCreateMutex();
    configASSERT(s_state_mutex);
    s_ping_end_group = xEventGroupCreate();
    configASSERT(s_ping_end_group);

    wifi_init();

    ESP_LOGI(TAG, "WiFi CSI flip ready: SSID '%s', window %ds, pings %d @ %d ms",
             CONFIG_CSI_FLIP_SSID, CONFIG_CSI_FLIP_WINDOW_S,
             CONFIG_CSI_FLIP_PING_COUNT, CONFIG_CSI_FLIP_PING_INTERVAL_MS);

    xTaskCreate(collection_task, "csi_collection", 4096, NULL, 5, NULL);
}
