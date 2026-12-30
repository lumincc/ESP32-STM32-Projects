#include <inttypes.h>
#include <math.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "csi_pose_rx";

#define FRAME_LEN 130
#define SUBCARRIER_COUNT 56
#define FRAME_VERSION 1

static volatile uint32_t s_seq;
static volatile uint32_t s_frames_emitted;
static volatile uint32_t s_frames_dropped;
static volatile uint32_t s_espnow_rx;

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static void build_frame(uint8_t frame[FRAME_LEN], const wifi_csi_info_t *data, uint32_t seq)
{
    memset(frame, 0, FRAME_LEN);
    frame[0] = 'C';
    frame[1] = 'P';
    frame[2] = FRAME_VERSION;
    frame[3] = SUBCARRIER_COUNT;
    put_u32(frame + 4, seq);
    frame[8] = (uint8_t)data->rx_ctrl.rssi;
    frame[9] = (uint8_t)data->rx_ctrl.channel;
    for (int i = 0; i < SUBCARRIER_COUNT; i++) {
        int32_t i_val = (int16_t)data->buf[2 * i];
        int32_t q_val = (int16_t)data->buf[2 * i + 1];
        uint32_t sum = (uint32_t)(i_val * i_val) + (uint32_t)(q_val * q_val);
        put_u16(frame + 12 + 2 * i, (uint16_t)sqrtf((float)sum));
    }
    put_u32(frame + 124, (uint32_t)data->rx_ctrl.timestamp);
    uint32_t checksum = 0;
    for (int i = 0; i < 128; i++) {
        checksum += frame[i];
    }
    put_u16(frame + 128, (uint16_t)checksum);
}

static void csi_callback(void *ctx, wifi_csi_info_t *data)
{
    (void)ctx;
    if (data == NULL || data->buf == NULL || data->len < SUBCARRIER_COUNT * 2) {
        s_frames_dropped++;
        return;
    }
    uint8_t frame[FRAME_LEN];
    build_frame(frame, data, s_seq++);
    uart_write_bytes(UART_NUM_1, frame, FRAME_LEN);
    s_frames_emitted++;
}

static void espnow_recv_cb(const esp_now_recv_info_t *info, const uint8_t *data, int data_len)
{
    (void)info;
    (void)data;
    (void)data_len;
    s_espnow_rx++;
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

static void uart_init(void)
{
    uart_config_t config = {
        .baud_rate = CONFIG_CSI_POSE_RX_BAUDRATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err = uart_param_config(UART_NUM_1, &config);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "uart_param_config failed: %s", esp_err_to_name(err));
        return;
    }
    err = uart_set_pin(UART_NUM_1, CONFIG_CSI_POSE_RX_UART_TX_GPIO,
                       CONFIG_CSI_POSE_RX_UART_RX_GPIO, UART_PIN_NO_CHANGE,
                       UART_PIN_NO_CHANGE);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "uart_set_pin failed: %s", esp_err_to_name(err));
        return;
    }
    err = uart_driver_install(UART_NUM_1, 256, 1024, 0, NULL, 0);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "uart_driver_install failed: %s", esp_err_to_name(err));
    }
}

static void stats_task(void *param)
{
    (void)param;
    uint32_t prev_emitted = 0;
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        uint32_t emitted = s_frames_emitted;
        ESP_LOGI(TAG, "stats: frames=%" PRIu32 " dropped=%" PRIu32 " espnow_rx=%" PRIu32 " frames/s=%" PRIu32,
                 emitted, s_frames_dropped, s_espnow_rx, emitted - prev_emitted);
        prev_emitted = emitted;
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

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    err = esp_wifi_set_channel(CONFIG_CSI_POSE_RX_CHANNEL, WIFI_SECOND_CHAN_NONE);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_wifi_set_channel failed: %s", esp_err_to_name(err));
    }
    err = esp_wifi_set_promiscuous(true);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_wifi_set_promiscuous failed: %s", esp_err_to_name(err));
    }

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(espnow_recv_cb));

    setup_csi();
    uart_init();

    ESP_LOGI(TAG, "CSI pose RX ready: channel %d, UART1 %d baud, TX GPIO %d, RX GPIO %d",
             CONFIG_CSI_POSE_RX_CHANNEL, CONFIG_CSI_POSE_RX_BAUDRATE,
             CONFIG_CSI_POSE_RX_UART_TX_GPIO, CONFIG_CSI_POSE_RX_UART_RX_GPIO);

    xTaskCreate(stats_task, "csi_pose_stats", 4096, NULL, 5, NULL);
}
