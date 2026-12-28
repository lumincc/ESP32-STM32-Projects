#include <string.h>

#include "driver/i2s_std.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "audio_node";

#define SAMPLE_RATE_HZ 16000
#define FRAME_BYTES 320

static SemaphoreHandle_t ip_sem;
static i2s_chan_handle_t tx_chan, rx_chan;

static void wifi_event_handler(void *arg, esp_event_base_t base,
                              int32_t event_id, void *event_data)
{
    (void)arg;
    (void)base;
    if (event_id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGI(TAG, "WiFi disconnected, reconnecting");
        ESP_ERROR_CHECK(esp_wifi_connect());
    } else if (event_id == IP_EVENT_STA_GOT_IP) {
        ESP_LOGI(TAG, "Got IP");
        xSemaphoreGive(ip_sem);
    }
}

static void init_i2s(void)
{
    i2s_chan_config_t chan_cfg =
        I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx_chan, &rx_chan));

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE_HZ),
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .bclk = CONFIG_AUDIO_NODE_BCLK_GPIO,
            .ws = CONFIG_AUDIO_NODE_WS_GPIO,
            .dout = CONFIG_AUDIO_NODE_DOUT_GPIO,
            .din = CONFIG_AUDIO_NODE_DIN_GPIO,
            .invert_flags = {
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_chan, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx_chan, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(tx_chan));
    ESP_ERROR_CHECK(i2s_channel_enable(rx_chan));
}

static void audio_task(void *param)
{
    (void)param;
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        ESP_LOGE(TAG, "UDP socket failed");
        return;
    }
    struct sockaddr_in peer = {
        .sin_family = AF_INET,
        .sin_port = htons(CONFIG_AUDIO_NODE_UDP_PORT),
    };
    inet_pton(AF_INET, CONFIG_AUDIO_NODE_PEER_IP, &peer.sin_addr);
    ESP_LOGI(TAG, "Streaming UDP audio to %s:%d",
             CONFIG_AUDIO_NODE_PEER_IP, CONFIG_AUDIO_NODE_UDP_PORT);

    uint8_t frame[FRAME_BYTES];
    while (1) {
        size_t got = 0;
        if (i2s_channel_read(rx_chan, frame, sizeof(frame), &got,
                             1000) != ESP_OK || got == 0) {
            continue;
        }
        if (sendto(sock, frame, got, 0, (struct sockaddr *)&peer,
                   sizeof(peer)) < 0) {
            ESP_LOGW(TAG, "UDP send failed errno=%d", errno);
        }
        size_t sent = 0;
        if (i2s_channel_write(tx_chan, frame, got, &sent, 1000) !=
            ESP_OK) {
            ESP_LOGW(TAG, "I2S write failed");
        }
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    ip_sem = xSemaphoreCreateBinary();
    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));
    esp_netif_inherent_config_t netif_cfg =
        ESP_NETIF_INHERENT_DEFAULT_WIFI_STA();
    esp_netif_create_wifi(WIFI_IF_STA, &netif_cfg);
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                              wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID,
                                              wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    wifi_config_t wifi_cfg = {
        .ap = {
            .ssid = CONFIG_AUDIO_NODE_SSID,
            .password = CONFIG_AUDIO_NODE_PASSWORD,
            .channel = 1,
            .authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_connect());
    if (xSemaphoreTake(ip_sem, pdMS_TO_TICKS(30000)) != pdTRUE) {
        ESP_LOGE(TAG, "WiFi connection timed out — placeholder SSID/password");
        return;
    }
    init_i2s();
    xTaskCreate(audio_task, "audio_task", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "Audio node ready: INMP441 DIN GPIO %d, "
             "MAX98357 DOUT GPIO %d, %d Hz/16-bit",
             CONFIG_AUDIO_NODE_DIN_GPIO, CONFIG_AUDIO_NODE_DOUT_GPIO,
             SAMPLE_RATE_HZ);
}
