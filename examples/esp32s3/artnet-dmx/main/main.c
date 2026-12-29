#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "driver/uart.h"
#include "esp_rom_sys.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "hal/uart_types.h"

#define TAG "artnet-dmx"

#define DMX_CHANNELS 512
#define DMX_BAUD 250000
#define ARTNET_PORT 6454
#define SACN_PORT 5568
#define ARTNET_HEADER_LEN 18
#define SACN_HEADER_LEN 138

static uint8_t dmx_buffer[DMX_CHANNELS];
static volatile bool dmx_dirty;
static int64_t last_send_us;

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)data;
    static EventGroupHandle_t *events;
    static int retry;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (retry < CONFIG_ARTNET_WIFI_MAX_RETRY) {
            esp_wifi_connect();
            retry++;
        } else {
            xEventGroupSetBits(*events, BIT1);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        retry = 0;
        xEventGroupSetBits(*events, BIT0);
    }
}

static bool wifi_init(EventGroupHandle_t *events_out)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    EventGroupHandle_t events = xEventGroupCreate();
    static EventGroupHandle_t saved;
    saved = events;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        wifi_event_handler, &saved, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        wifi_event_handler, &saved, NULL));
    wifi_config_t wifi_cfg = {0};
    strlcpy((char *)wifi_cfg.sta.ssid, CONFIG_ARTNET_WIFI_SSID,
            sizeof(wifi_cfg.sta.ssid));
    strlcpy((char *)wifi_cfg.sta.password, CONFIG_ARTNET_WIFI_PASSWORD,
            sizeof(wifi_cfg.sta.password));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    EventBits_t bits = xEventGroupWaitBits(events, BIT0 | BIT1, pdTRUE, pdFALSE,
                                           pdMS_TO_TICKS(20000));
    *events_out = events;
    return (bits & BIT0) != 0;
}

static void dmx_init(void)
{
    uart_config_t cfg = {
        .baud_rate = DMX_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_2,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, CONFIG_ARTNET_DMX_TX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));
}

static void dmx_send_frame(void)
{
    uint8_t start_code = 0x00;
    /* BREAK: invert TXD so the line stays low */
    ESP_ERROR_CHECK(uart_set_line_inverse(UART_NUM_1, UART_SIGNAL_TXD_INV));
    esp_rom_delay_us(CONFIG_ARTNET_DMX_BREAK_US);
    ESP_ERROR_CHECK(uart_set_line_inverse(UART_NUM_1, 0));
    esp_rom_delay_us(CONFIG_ARTNET_DMX_MAB_US);
    uart_write_bytes(UART_NUM_1, &start_code, 1);
    uart_write_bytes(UART_NUM_1, (const char *)dmx_buffer, DMX_CHANNELS);
    uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(100));
    last_send_us = esp_timer_get_time();
}

static void dmx_task(void *arg)
{
    (void)arg;
    while (1) {
        if (dmx_dirty) {
            int64_t now = esp_timer_get_time();
            int64_t min_us = (int64_t)CONFIG_ARTNET_DMX_REFRESH_MS * 1000;
            if (now - last_send_us >= min_us) {
                dmx_dirty = false;
                dmx_send_frame();
            }
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

static void apply_packet(const uint8_t *data, size_t len)
{
    if (len >= ARTNET_HEADER_LEN && memcmp(data, "Art-Net\0", 8) == 0 &&
        data[8] == 0x00 && data[9] == 0x50) { /* OpDmx */
        uint16_t length = (uint16_t)((data[16] << 8) | data[17]);
        uint16_t universe = (uint16_t)((data[14] << 8) | data[15]);
        if (universe != (uint16_t)CONFIG_ARTNET_UNIVERSE) {
            return;
        }
        size_t n = length < DMX_CHANNELS ? length : DMX_CHANNELS;
        if (ARTNET_HEADER_LEN + n > len) {
            n = len > ARTNET_HEADER_LEN ? len - ARTNET_HEADER_LEN : 0;
        }
        memcpy(dmx_buffer, data + ARTNET_HEADER_LEN, n);
        dmx_dirty = true;
        return;
    }
    if (len >= SACN_HEADER_LEN && data[0] == 0x00 && data[1] == 0x10 &&
        data[2] == 0x00 && data[3] == 0x10 && data[4] == 0x00 && data[5] == 0x40) {
        /* E1.31 DMX packet: universe at bytes 106-107 */
        uint16_t universe = (uint16_t)((data[106] << 8) | data[107]);
        if (universe != (uint16_t)CONFIG_ARTNET_SACN_UNIVERSE) {
            return;
        }
        uint16_t length = (uint16_t)((data[123] << 8) | data[124]);
        size_t n = length < DMX_CHANNELS ? length : DMX_CHANNELS;
        if (SACN_HEADER_LEN + n > len) {
            n = len > SACN_HEADER_LEN ? len - SACN_HEADER_LEN : 0;
        }
        memcpy(dmx_buffer, data + SACN_HEADER_LEN, n);
        dmx_dirty = true;
    }
}

static void udp_task(void *arg)
{
    (void)arg;
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "UDP socket failed");
        vTaskDelete(NULL);
        return;
    }
    int one = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(ARTNET_PORT),
        .sin_addr = { .s_addr = htonl(INADDR_ANY) },
    };
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        ESP_LOGE(TAG, "Art-Net bind failed");
        close(sock);
        vTaskDelete(NULL);
        return;
    }
    int sacn_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sacn_sock >= 0) {
        setsockopt(sacn_sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        addr.sin_port = htons(SACN_PORT);
        if (bind(sacn_sock, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
            ESP_LOGW(TAG, "sACN bind failed; Art-Net only");
            close(sacn_sock);
            sacn_sock = -1;
        }
    }
    ESP_LOGI(TAG, "listening Art-Net %d, sACN %d", ARTNET_PORT, SACN_PORT);
    uint8_t buf[1024];
    fd_set rfds;
    struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
    while (1) {
        FD_ZERO(&rfds);
        FD_SET(sock, &rfds);
        if (sacn_sock >= 0) {
            FD_SET(sacn_sock, &rfds);
        }
        int maxfd = sacn_sock > sock ? sacn_sock : sock;
        int rc = select(maxfd + 1, &rfds, NULL, NULL, &tv);
        if (rc <= 0) {
            continue;
        }
        if (FD_ISSET(sock, &rfds)) {
            ssize_t n = recv(sock, buf, sizeof(buf), 0);
            if (n > 0) {
                apply_packet(buf, (size_t)n);
            }
        }
        if (sacn_sock >= 0 && FD_ISSET(sacn_sock, &rfds)) {
            ssize_t n = recv(sacn_sock, buf, sizeof(buf), 0);
            if (n > 0) {
                apply_packet(buf, (size_t)n);
            }
        }
    }
}

void app_main(void)
{
    memset(dmx_buffer, 0, sizeof(dmx_buffer));
    dmx_init();
    EventGroupHandle_t wifi_events;
    bool connected = wifi_init(&wifi_events);
    if (!connected) {
        ESP_LOGW(TAG, "Wi-Fi not connected; packets will not arrive");
    }
    xTaskCreate(dmx_task, "dmx", 4096, NULL, 5, NULL);
    xTaskCreate(udp_task, "udp", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "artnet-dmx ready: Art-Net universe %d, sACN universe %d",
             CONFIG_ARTNET_UNIVERSE, CONFIG_ARTNET_SACN_UNIVERSE);
}
