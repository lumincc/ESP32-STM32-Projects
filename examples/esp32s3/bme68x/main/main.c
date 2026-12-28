#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "bme68x";

#define TIMEOUT_MS 1000
#define REG_CHIP_ID 0x60
#define REG_CALIB_START 0x10
#define REG_CTRL_MEAS 0x74
#define REG_CTRL_HUM 0x75
#define REG_STATUS 0x1F
#define REG_DATA 0x33

static i2c_master_dev_handle_t dev_handle;

static esp_err_t reg_write(uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = {reg, value};
    return i2c_master_transmit(dev_handle, buf, sizeof(buf),
                               TIMEOUT_MS / portTICK_PERIOD_MS);
}

static esp_err_t reg_read(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(dev_handle, &reg, 1, data, len,
                                       TIMEOUT_MS / portTICK_PERIOD_MS);
}

static uint32_t read_u32le(const uint8_t *data, int offset)
{
    return (uint32_t)data[offset] |
           ((uint32_t)data[offset + 1] << 8) |
           ((uint32_t)data[offset + 2] << 16);
}

void app_main(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_BME68X_SDA_GPIO,
        .scl_io_num = CONFIG_BME68X_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_BME68X_ADDR,
        .scl_speed_hz = CONFIG_BME68X_I2C_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config,
                                              &dev_handle));

    uint8_t chip_id = 0;
    ESP_ERROR_CHECK(reg_read(REG_CHIP_ID, &chip_id, 1));
    ESP_LOGI(TAG, "Chip ID 0x%02X (0xD1=BME680, 0xD3=BME688), "
             "addr 0x%02X",
             chip_id, CONFIG_BME68X_ADDR);

    uint8_t calib[80] = {0};
    if (reg_read(REG_CALIB_START, calib, sizeof(calib)) == ESP_OK) {
        ESP_LOGI(TAG, "Calibration block 0x%02X..0x%02X first "
                 "8 bytes: %02X %02X %02X %02X %02X %02X %02X "
                 "%02X", REG_CALIB_START, REG_CALIB_START + 79,
                 calib[0], calib[1], calib[2], calib[3], calib[4],
                 calib[5], calib[6], calib[7]);
    } else {
        ESP_LOGW(TAG, "Calibration read failed");
    }

    ESP_ERROR_CHECK(reg_write(REG_CTRL_HUM, 0x01));
    ESP_ERROR_CHECK(reg_write(REG_CTRL_MEAS, 0x13));
    ESP_LOGI(TAG, "Measurement enabled (temperature, pressure, "
             "humidity, gas)");

    while (1) {
        uint8_t status = 0;
        uint8_t data[12] = {0};
        if (reg_read(REG_STATUS, &status, 1) != ESP_OK ||
            reg_read(REG_DATA, data, sizeof(data)) != ESP_OK) {
            ESP_LOGW(TAG, "Sample read failed");
        } else {
            ESP_LOGI(TAG, "Status 0x%02X, raw pressure %u, raw "
                     "temperature %u, raw humidity %u, raw gas %u",
                     status, read_u32le(data, 0), read_u32le(data, 3),
                     read_u32le(data, 6), read_u32le(data, 9));
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_BME68X_SAMPLE_INTERVAL_MS));
    }
}
