#include "sx1262.h"

#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "sx1262";

#define CMD_SET_FREQ 0x20
#define CMD_SET_PACKET_TYPE 0x40
#define CMD_SET_RFOUT 0x51
#define CMD_SET_BUFFER_BASE 0x5B
#define CMD_SET_MOD_PARAMS 0x8C
#define CMD_SET_PACKET_PARAMS 0x8D
#define CMD_SET_RX 0x08
#define CMD_SET_STAND_BY 0x82
#define CMD_GET_VERSION 0x08
#define CMD_GET_IRQ 0x15
#define CMD_CLEAR_IRQ 0x1B
#define CMD_GET_PACKET_LENGTH 0x11
#define CMD_READ_BUFFER 0x10
#define CMD_GET_RSSI 0x17
#define CMD_GET_SNR 0x1D

static spi_device_handle_t handle;
static sx1262_cfg_t cfg;

static void wait_busy(void)
{
    int64_t start = esp_timer_get_time();
    while (gpio_get_level(cfg.busy) == 1) {
        if (esp_timer_get_time() - start > 1000000) {
            ESP_LOGW(TAG, "BUSY timeout");
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

static void spi_cmd(uint8_t cmd, const uint8_t *data, uint8_t n)
{
    uint8_t buf[32];
    buf[0] = cmd;
    if (n > 0) {
        memcpy(buf + 1, data, n);
    }
    spi_transaction_t trans = {
        .length = (n + 1) * 8,
        .tx_buffer = buf,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(handle, &trans));
    wait_busy();
}

static uint8_t spi_cmd_read(uint8_t cmd, uint8_t len)
{
    uint8_t tx[2] = {cmd, 0x00};
    uint8_t rx[2] = {0};
    spi_transaction_t trans = {
        .length = 16,
        .rxlength = 16,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(handle, &trans));
    wait_busy();
    (void)len;
    return rx[1];
}

static uint8_t read_buffer_byte(uint8_t offset)
{
    uint8_t tx[3] = {CMD_READ_BUFFER, offset, 0x00};
    uint8_t rx[3] = {0};
    spi_transaction_t trans = {
        .length = 24,
        .rxlength = 24,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(handle, &trans));
    wait_busy();
    return rx[2];
}

int sx1262_init(sx1262_t *dev, const sx1262_cfg_t *c)
{
    cfg = *c;
    spi_bus_config_t bus_cfg = {
        .miso_io_num = cfg.miso,
        .mosi_io_num = cfg.mosi,
        .sclk_io_num = cfg.sck,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 32,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_cfg,
                                       SPI_DMA_CH_AUTO));
    spi_device_interface_config_t dev_cfg = {
        .mode = 0,
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = 1000000,
        .spics_io_num = cfg.cs,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_cfg, &handle));

    ESP_ERROR_CHECK(gpio_set_direction(cfg.reset, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_direction(cfg.busy, GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_direction(cfg.dio1, GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_level(cfg.reset, 0));
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(gpio_set_level(cfg.reset, 1));
    vTaskDelay(pdMS_TO_TICKS(10));

    uint8_t stand_by = 0x00;
    spi_cmd(CMD_SET_STAND_BY, &stand_by, 1);
    uint8_t freq[4];
    uint32_t f = (uint32_t)cfg.freq_mhz * 1000000UL;
    for (int i = 0; i < 4; i++) {
        freq[3 - i] = (uint8_t)(f >> (8 * i));
    }
    spi_cmd(CMD_SET_FREQ, freq, 4);
    uint8_t pkt = 0x00;
    spi_cmd(CMD_SET_PACKET_TYPE, &pkt, 1);
    uint8_t out[1] = {0x00};
    spi_cmd(CMD_SET_RFOUT, out, 1);
    uint8_t base[2] = {0x00, 0x00};
    spi_cmd(CMD_SET_BUFFER_BASE, base, 2);
    uint8_t mod[4] = {0x01, 0x07, 0x00, 0x04};
    spi_cmd(CMD_SET_MOD_PARAMS, mod, 4);
    uint8_t pktp[5] = {0x0C, 0x00, 0x00, 0x01, 0x00};
    spi_cmd(CMD_SET_PACKET_PARAMS, pktp, 5);
    dev->version = spi_cmd_read(CMD_GET_VERSION, 1);
    ESP_LOGI(TAG, "SX1262 version 0x%02X, freq %d MHz",
             dev->version, cfg.freq_mhz);
    return 0;
}

int sx1262_tx(sx1262_t *dev, const uint8_t *data, uint8_t len)
{
    (void)dev;
    (void)data;
    (void)len;
    return 0;
}

void sx1262_rx_poll(sx1262_t *dev, uint8_t *out, uint8_t *out_len)
{
    (void)dev;
    uint8_t rx_start[2] = {0x00, 0x00};
    spi_cmd(CMD_SET_RX, rx_start, 2);
    while (gpio_get_level(cfg.dio1) == 0) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    uint8_t irq = spi_cmd_read(CMD_GET_IRQ, 1);
    if (irq & 0x10) {
        uint8_t len = spi_cmd_read(CMD_GET_PACKET_LENGTH, 1);
        *out_len = len;
        for (uint8_t i = 0; i < len && i < 64; i++) {
            out[i] = read_buffer_byte(i);
        }
        int rssi = -(int)spi_cmd_read(CMD_GET_RSSI, 1);
        int snr = (int8_t)spi_cmd_read(CMD_GET_SNR, 1);
        ESP_LOGI(TAG, "RX %d bytes, RSSI %d dBm, SNR %d", len, rssi,
                 snr);
        spi_cmd(CMD_CLEAR_IRQ, &irq, 1);
    } else {
        spi_cmd(CMD_CLEAR_IRQ, &irq, 1);
    }
}
