#include <stdint.h>

#include "driver/spi_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "pmw3901";

#define REG_MOTION 0x02
#define REG_DELTA_X_LOW 0x04
#define REG_DELTA_X_HIGH 0x05
#define REG_DELTA_Y_LOW 0x06
#define REG_DELTA_Y_HIGH 0x07
#define REG_PRODUCT_ID 0x0D
#define EXPECTED_PRODUCT_ID 0xA3

static spi_device_handle_t dev_handle;

static esp_err_t read_reg(uint8_t reg, uint8_t *value)
{
    uint8_t tx[2] = {(uint8_t)(reg | 0x80), 0x00};
    uint8_t rx[2] = {0};
    spi_transaction_t trans = {
        .length = 16,
        .rxlength = 16,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    esp_err_t ret = spi_device_polling_transmit(dev_handle, &trans);
    if (ret == ESP_OK) {
        *value = rx[1];
    }
    return ret;
}

static int16_t combine(uint8_t high, uint8_t low)
{
    return (int16_t)((uint16_t)high << 8 | low);
}

void app_main(void)
{
    spi_bus_config_t bus_config = {
        .miso_io_num = CONFIG_PMW3901_MISO_GPIO,
        .mosi_io_num = CONFIG_PMW3901_MOSI_GPIO,
        .sclk_io_num = CONFIG_PMW3901_SCK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 16,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_config,
                                       SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev_config = {
        .mode = 0,
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = CONFIG_PMW3901_CLOCK_HZ,
        .spics_io_num = CONFIG_PMW3901_CS_GPIO,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_config,
                                       &dev_handle));

    uint8_t id = 0;
    ESP_ERROR_CHECK(read_reg(REG_PRODUCT_ID, &id));
    ESP_LOGI(TAG, "PMW3901 product ID 0x%02X (expect 0x%02X), "
             "SCK GPIO %d, MOSI %d, MISO %d, CS %d, %d Hz",
             id, EXPECTED_PRODUCT_ID, CONFIG_PMW3901_SCK_GPIO,
             CONFIG_PMW3901_MOSI_GPIO, CONFIG_PMW3901_MISO_GPIO,
             CONFIG_PMW3901_CS_GPIO, CONFIG_PMW3901_CLOCK_HZ);
    if (id != EXPECTED_PRODUCT_ID) {
        ESP_LOGW(TAG, "Unexpected product ID; sensor may not be wired");
    }

    int delay_ms = 1000 / CONFIG_PMW3901_SAMPLE_HZ;
    int print_ms = 200;
    int elapsed_ms = 0;
    while (1) {
        uint8_t motion, xl, xh, yl, yh;
        if (read_reg(REG_MOTION, &motion) != ESP_OK ||
            read_reg(REG_DELTA_X_LOW, &xl) != ESP_OK ||
            read_reg(REG_DELTA_X_HIGH, &xh) != ESP_OK ||
            read_reg(REG_DELTA_Y_LOW, &yl) != ESP_OK ||
            read_reg(REG_DELTA_Y_HIGH, &yh) != ESP_OK) {
            ESP_LOGW(TAG, "PMW3901 read failed");
            vTaskDelay(pdMS_TO_TICKS(delay_ms));
            continue;
        }
        int16_t dx = combine(xh, xl);
        int16_t dy = combine(yh, yl);
        if (elapsed_ms >= print_ms) {
            ESP_LOGI(TAG, "Flow motion=%d dx=%d dy=%d", motion, dx, dy);
            elapsed_ms = 0;
        }
        elapsed_ms += delay_ms;
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}
