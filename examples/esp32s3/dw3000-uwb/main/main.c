#include <stdint.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "dw3000";

#define REG_CHIP_ID 0x00
#define REG_SYSTEM_TIME 0x01
#define EXPECTED_CHIP_ID 0x3000

static spi_device_handle_t dev_handle;

static void spi_tx(const uint8_t *data, size_t len)
{
    spi_transaction_t trans = {
        .length = len * 8,
        .tx_buffer = data,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(dev_handle, &trans));
}

static esp_err_t dw3000_read_reg(uint8_t reg, uint8_t *data, size_t len)
{
    uint8_t cmd = (uint8_t)(0xC0 | reg);
    spi_tx(&cmd, 1);
    uint8_t dummy = 0x00;
    spi_transaction_t trans = {
        .length = len * 8,
        .tx_buffer = &dummy,
        .rx_buffer = data,
    };
    return spi_device_polling_transmit(dev_handle, &trans);
}

static void dw3000_reset(void)
{
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_DW3000_RST_GPIO,
                                       GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_DW3000_IRQ_GPIO,
                                       GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_DW3000_RST_GPIO, 0));
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_DW3000_RST_GPIO, 1));
    vTaskDelay(pdMS_TO_TICKS(100));
}

void app_main(void)
{
    spi_bus_config_t bus_config = {
        .miso_io_num = CONFIG_DW3000_MISO_GPIO,
        .mosi_io_num = CONFIG_DW3000_MOSI_GPIO,
        .sclk_io_num = CONFIG_DW3000_SCK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 16,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_config,
                                       SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev_config = {
        .mode = 0,
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = CONFIG_DW3000_SPI_CLOCK_HZ,
        .spics_io_num = CONFIG_DW3000_CS_GPIO,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_config,
                                       &dev_handle));

    ESP_LOGI(TAG, "DW3000: SCK GPIO %d, MOSI GPIO %d, MISO GPIO %d, "
             "CS GPIO %d, IRQ GPIO %d, RST GPIO %d, %d Hz",
             CONFIG_DW3000_SCK_GPIO, CONFIG_DW3000_MOSI_GPIO,
             CONFIG_DW3000_MISO_GPIO, CONFIG_DW3000_CS_GPIO,
             CONFIG_DW3000_IRQ_GPIO, CONFIG_DW3000_RST_GPIO,
             CONFIG_DW3000_SPI_CLOCK_HZ);

    dw3000_reset();

    uint8_t chip_id_bytes[2] = {0, 0};
    if (dw3000_read_reg(REG_CHIP_ID, chip_id_bytes,
                        sizeof(chip_id_bytes)) == ESP_OK) {
        uint16_t chip_id = (uint16_t)chip_id_bytes[0] << 8 |
                           chip_id_bytes[1];
        ESP_LOGI(TAG, "Chip ID 0x%04X (expect 0x%04X)",
                 chip_id, EXPECTED_CHIP_ID);
    } else {
        ESP_LOGW(TAG, "Chip ID read failed");
    }

    while (1) {
        uint8_t time_bytes[5] = {0, 0, 0, 0, 0};
        if (dw3000_read_reg(REG_SYSTEM_TIME, time_bytes,
                            sizeof(time_bytes)) == ESP_OK) {
            ESP_LOGI(TAG, "System time raw: %02X %02X %02X %02X %02X, "
                     "IRQ level %d",
                     time_bytes[0], time_bytes[1], time_bytes[2],
                     time_bytes[3], time_bytes[4],
                     gpio_get_level(CONFIG_DW3000_IRQ_GPIO));
        } else {
            ESP_LOGW(TAG, "System time read failed");
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_DW3000_POLL_INTERVAL_MS));
    }
}
