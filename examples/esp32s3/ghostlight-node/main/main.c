#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lwip/inet.h"
#include "lwip/ip4_addr.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_eth.h"
#include "esp_eth_mac_spi.h"
#include "esp_eth_phy.h"
#include "esp_eth_netif_glue.h"
#include "nvs_flash.h"
#include "driver/spi_master.h"
#include "driver/uart.h"

#include "sdkconfig.h"

static const char *TAG = "ghostlight";

#define RS485_PORT_COUNT 2
#define RS485_RX_QUEUE_SIZE 1024
#define RS485_TX_QUEUE_SIZE 1024
#define RS485_POLL_TIMEOUT_MS 100
#define RS485_HEX_LOG_MAX 16

typedef struct {
    bool eth_link_up;
    struct in_addr eth_ip;
    bool eth_ip_valid;
    uint32_t rs485_rx[RS485_PORT_COUNT];
    uint32_t rs485_tx[RS485_PORT_COUNT];
    int64_t uptime_base_us;
} node_state_t;

typedef struct {
    uart_port_t port;
    int tx_gpio;
    int rx_gpio;
    int index;
} rs485_port_cfg_t;

static node_state_t s_state;
static SemaphoreHandle_t s_state_mutex;

static void state_lock(void)
{
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
}

static void state_unlock(void)
{
    xSemaphoreGive(s_state_mutex);
}

static void state_set_link(bool up)
{
    state_lock();
    s_state.eth_link_up = up;
    state_unlock();
}

static void state_set_ip(struct in_addr ip)
{
    state_lock();
    s_state.eth_ip = ip;
    s_state.eth_ip_valid = true;
    state_unlock();
}

static void state_add_rx(int index, uint32_t count)
{
    state_lock();
    s_state.rs485_rx[index] += count;
    state_unlock();
}

static void state_add_tx(int index, uint32_t count)
{
    state_lock();
    s_state.rs485_tx[index] += count;
    state_unlock();
}

static node_state_t state_snapshot(void)
{
    node_state_t snapshot;
    state_lock();
    snapshot = s_state;
    state_unlock();
    return snapshot;
}

static void eth_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_base;
    (void)event_data;
    switch (event_id) {
    case ETHERNET_EVENT_START:
        ESP_LOGI(TAG, "Ethernet started");
        break;
    case ETHERNET_EVENT_CONNECTED:
        state_set_link(true);
        ESP_LOGI(TAG, "Ethernet link up");
        break;
    case ETHERNET_EVENT_DISCONNECTED:
        state_set_link(false);
        ESP_LOGI(TAG, "Ethernet link down");
        break;
    case ETHERNET_EVENT_STOP:
        ESP_LOGI(TAG, "Ethernet stopped");
        break;
    default:
        break;
    }
}

static void got_ip_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_base;
    (void)event_id;
    ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
    struct in_addr ip;
    ip.s_addr = event->ip_info.ip.addr;
    state_set_ip(ip);
    ESP_LOGI(TAG, "Ethernet got IP " IPSTR, IP2STR(&event->ip_info.ip));
}

static void init_w5500_ethernet(void)
{
    spi_bus_config_t buscfg = {
        .miso_io_num = CONFIG_GHOST_W5500_MISO_GPIO,
        .mosi_io_num = CONFIG_GHOST_W5500_MOSI_GPIO,
        .sclk_io_num = CONFIG_GHOST_W5500_SCK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 1536,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO));

    spi_device_interface_config_t spi_devcfg = {
        .mode = 0,
        .clock_speed_hz = CONFIG_GHOST_W5500_CLOCK_HZ,
        .spics_io_num = CONFIG_GHOST_W5500_CS_GPIO,
        .queue_size = 1,
    };

    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.reset_gpio_num = CONFIG_GHOST_W5500_RST_GPIO;

    eth_w5500_config_t w5500_config = ETH_W5500_DEFAULT_CONFIG(SPI2_HOST, &spi_devcfg);
    w5500_config.int_gpio_num = CONFIG_GHOST_W5500_INT_GPIO;
    w5500_config.poll_period_ms = 0;

    esp_eth_mac_t *mac = esp_eth_mac_new_w5500(&w5500_config, &mac_config);
    if (mac == NULL) {
        ESP_LOGE(TAG, "W5500 MAC creation failed");
        return;
    }
    esp_eth_phy_t *phy = esp_eth_phy_new_w5500(&phy_config);
    if (phy == NULL) {
        ESP_LOGE(TAG, "W5500 PHY creation failed");
        mac->del(mac);
        return;
    }

    esp_eth_handle_t eth_handle = NULL;
    esp_eth_config_t eth_config = ETH_DEFAULT_CONFIG(mac, phy);
    if (esp_eth_driver_install(&eth_config, &eth_handle) != ESP_OK) {
        ESP_LOGE(TAG, "Ethernet driver install failed");
        mac->del(mac);
        phy->del(phy);
        return;
    }

    esp_netif_config_t netif_cfg = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *eth_netif = esp_netif_new(&netif_cfg);
    if (eth_netif == NULL) {
        ESP_LOGE(TAG, "Ethernet netif creation failed");
        esp_eth_driver_uninstall(eth_handle);
        return;
    }
    esp_eth_netif_glue_handle_t glue = esp_eth_new_netif_glue(eth_handle);
    if (glue == NULL) {
        ESP_LOGE(TAG, "Ethernet netif glue creation failed");
        esp_netif_destroy(eth_netif);
        esp_eth_driver_uninstall(eth_handle);
        return;
    }
    if (esp_netif_attach(eth_netif, glue) != ESP_OK) {
        ESP_LOGE(TAG, "Ethernet netif attach failed");
        esp_eth_del_netif_glue(glue);
        esp_netif_destroy(eth_netif);
        esp_eth_driver_uninstall(eth_handle);
        return;
    }

    ESP_ERROR_CHECK(esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, &eth_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, &got_ip_event_handler, NULL));
    ESP_ERROR_CHECK(esp_eth_start(eth_handle));
}

static void rs485_task(void *arg)
{
    rs485_port_cfg_t *cfg = (rs485_port_cfg_t *)arg;
    uint8_t buf[128];
    for (;;) {
        int len = uart_read_bytes(cfg->port, buf, sizeof(buf), pdMS_TO_TICKS(RS485_POLL_TIMEOUT_MS));
        if (len <= 0) {
            continue;
        }
        state_add_rx(cfg->index, (uint32_t)len);
        int written = uart_write_bytes(cfg->port, (const char *)buf, len);
        if (written > 0) {
            state_add_tx(cfg->index, (uint32_t)written);
        }
        int show = len < RS485_HEX_LOG_MAX ? len : RS485_HEX_LOG_MAX;
        char hex[RS485_HEX_LOG_MAX * 3];
        int hex_len = 0;
        for (int i = 0; i < show; i++) {
            hex_len += snprintf(hex + hex_len, sizeof(hex) - (size_t)hex_len, "%02x ", buf[i]);
        }
        if (len > show) {
            ESP_LOGI(TAG, "RS485-%d rx %d bytes: %s... (%d more)", cfg->index + 1, len, hex, len - show);
        } else {
            ESP_LOGI(TAG, "RS485-%d rx %d bytes: %s", cfg->index + 1, len, hex);
        }
    }
}

static esp_err_t rs485_port_init(const rs485_port_cfg_t *cfg)
{
    uart_config_t uart_cfg = {
        .baud_rate = CONFIG_GHOST_RS485_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(cfg->port, &uart_cfg));
    ESP_ERROR_CHECK(uart_set_pin(cfg->port, cfg->tx_gpio, cfg->rx_gpio, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_set_mode(cfg->port, UART_MODE_RS485_HALF_DUPLEX));
    return uart_driver_install(cfg->port, RS485_RX_QUEUE_SIZE, RS485_TX_QUEUE_SIZE, 0, NULL, 0);
}

static void heartbeat_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_GHOST_HEARTBEAT_S * 1000U));
        node_state_t snap = state_snapshot();
        ip4_addr_t ip4;
        ip4.addr = snap.eth_ip_valid ? snap.eth_ip.s_addr : 0;
        char ip_str[16];
        snprintf(ip_str, sizeof(ip_str), IPSTR, IP2STR(&ip4));
        uint64_t uptime_s = (uint64_t)((esp_timer_get_time() - snap.uptime_base_us) / 1000000LL);
        ESP_LOGI(TAG, "heartbeat: eth_link=%s eth_ip=%s rs485_1 rx=%lu tx=%lu rs485_2 rx=%lu tx=%lu uptime=%lus",
                 snap.eth_link_up ? "up" : "down", ip_str,
                 (unsigned long)snap.rs485_rx[0], (unsigned long)snap.rs485_tx[0],
                 (unsigned long)snap.rs485_rx[1], (unsigned long)snap.rs485_tx[1],
                 (unsigned long)uptime_s);
    }
}

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    } else {
        ESP_ERROR_CHECK(ret);
    }
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    memset(&s_state, 0, sizeof(s_state));
    s_state.uptime_base_us = esp_timer_get_time();
    s_state_mutex = xSemaphoreCreateMutex();
    if (s_state_mutex == NULL) {
        ESP_LOGE(TAG, "State mutex creation failed");
        return;
    }

    init_w5500_ethernet();

    static rs485_port_cfg_t rs485_ports[RS485_PORT_COUNT] = {
        { .port = UART_NUM_1, .tx_gpio = CONFIG_GHOST_RS485_1_TX_GPIO, .rx_gpio = CONFIG_GHOST_RS485_1_RX_GPIO, .index = 0 },
        { .port = UART_NUM_2, .tx_gpio = CONFIG_GHOST_RS485_2_TX_GPIO, .rx_gpio = CONFIG_GHOST_RS485_2_RX_GPIO, .index = 1 },
    };
    for (int i = 0; i < RS485_PORT_COUNT; i++) {
        ESP_ERROR_CHECK(rs485_port_init(&rs485_ports[i]));
    }

    ESP_LOGI(TAG, "Ghostlight node ready: W5500 CS GPIO %d, RS485-1 TX/RX %d/%d, RS485-2 TX/RX %d/%d, baud %d, heartbeat %ds",
             CONFIG_GHOST_W5500_CS_GPIO,
             CONFIG_GHOST_RS485_1_TX_GPIO, CONFIG_GHOST_RS485_1_RX_GPIO,
             CONFIG_GHOST_RS485_2_TX_GPIO, CONFIG_GHOST_RS485_2_RX_GPIO,
             CONFIG_GHOST_RS485_BAUD, CONFIG_GHOST_HEARTBEAT_S);

    for (int i = 0; i < RS485_PORT_COUNT; i++) {
        xTaskCreate(&rs485_task, "rs485", 4096, &rs485_ports[i], 5, NULL);
    }
    xTaskCreate(&heartbeat_task, "heartbeat", 4096, NULL, 5, NULL);
}
