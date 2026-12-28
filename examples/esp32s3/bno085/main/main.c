#include <stdint.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "bno085";

#define REG_CHIP_ID 0x00
#define REG_PAGE_ID 0x07
#define REG_SENSOR_HUB 0x3E
#define TIMEOUT_MS 1000

static i2c_master_dev_handle_t dev_handle;

static esp_err_t reg_read(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(dev_handle, &reg, 1, data, len,
                                       TIMEOUT_MS / portTICK_PERIOD_MS);
}

static esp_err_t reg_write(uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = {reg, value};
    return i2c_master_transmit(dev_handle, buf, sizeof(buf),
                               TIMEOUT_MS / portTICK_PERIOD_MS);
}

void app_main(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_BNO085_SDA_GPIO,
        .scl_io_num = CONFIG_BNO085_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_BNO085_I2C_ADDR,
        .scl_speed_hz = CONFIG_BNO085_I2C_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config,
                                              &dev_handle));

    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_BNO085_INT_GPIO,
                                       GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_BNO085_RST_GPIO,
                                       GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_BNO085_RST_GPIO, 0));
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_BNO085_RST_GPIO, 1));
    vTaskDelay(pdMS_TO_TICKS(100));

    uint8_t chip_id = 0;
    ESP_ERROR_CHECK(reg_read(REG_CHIP_ID, &chip_id, 1));
    ESP_LOGI(TAG, "BNO085 chip ID 0x%02X (expect 0x%02X), addr 0x%02X",
             chip_id, 0x0F, CONFIG_BNO085_I2C_ADDR);
    ESP_ERROR_CHECK(reg_write(REG_PAGE_ID, 0x00));
    uint8_t page = 0;
    ESP_ERROR_CHECK(reg_read(REG_PAGE_ID, &page, 1));
    ESP_LOGI(TAG, "Page ID 0x%02X", page);

    while (1) {
        uint8_t hub = 0;
        if (reg_read(REG_SENSOR_HUB, &hub, 1) == ESP_OK) {
            ESP_LOGI(TAG, "Sensor hub 0x%02X, INT level %d",
                     hub, gpio_get_level(CONFIG_BNO085_INT_GPIO));
        } else {
            ESP_LOGW(TAG, "BNO085 read failed");
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_BNO085_PRINT_INTERVAL_MS));
    }
}
