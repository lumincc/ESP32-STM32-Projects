#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "tmag3001";

#define REG_DEVICE_CONFIG 0x00
#define REG_MEASUREMENT_CONFIG 0x01
#define REG_FIELD_X 0x02
#define REG_FIELD_Y 0x04
#define REG_FIELD_Z 0x06
#define REG_TEMPERATURE 0x08
#define REG_STATUS 0x0A

#define STATUS_DATA_READY 0x80
#define STATUS_SATURATED 0x40

#define CONFIG_SOFTWARE_RESET 0x80
#define CONFIG_TEMP_SENSOR_ENABLE 0x40

#define MEASUREMENT_MODE_CONTINUOUS 0x03

#define TIMEOUT_MS 1000
#define POLL_TIMEOUT_MS 200
#define POLL_INTERVAL_MS 5

#define FIELD_SCALE_MT 0.0625f
#define TEMP_SCALE_C 0.0625f

typedef struct {
    int16_t x_raw;
    int16_t y_raw;
    int16_t z_raw;
    int16_t temp_raw;
    float x_mt;
    float y_mt;
    float z_mt;
    float temp_c;
    float heading_deg;
    float magnitude_mt;
    bool data_ready;
    bool saturated;
} tmag3001_reading_t;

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

static int16_t be16(const uint8_t *p)
{
    return (int16_t)((uint16_t)p[0] << 8 | p[1]);
}

static uint8_t measurement_config(void)
{
    return ((uint8_t)(CONFIG_TMAG3001_AVERAGING & 0x03) << 6) |
           ((uint8_t)(CONFIG_TMAG3001_DATA_RATE & 0x03) << 4) |
           MEASUREMENT_MODE_CONTINUOUS;
}

static esp_err_t read_block16(uint8_t reg, int16_t *out)
{
    uint8_t buf[2];
    esp_err_t err = reg_read(reg, buf, sizeof(buf));
    if (err == ESP_OK) {
        *out = be16(buf);
    }
    return err;
}

static esp_err_t read_reading(tmag3001_reading_t *reading)
{
    *reading = (tmag3001_reading_t){0};

    uint8_t status = 0;
    int waited_ms = 0;
    while (waited_ms <= POLL_TIMEOUT_MS) {
        esp_err_t err = reg_read(REG_STATUS, &status, 1);
        if (err != ESP_OK) {
            return err;
        }
        if ((status & STATUS_DATA_READY) != 0) {
            reading->data_ready = true;
            reading->saturated = (status & STATUS_SATURATED) != 0;
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(POLL_INTERVAL_MS));
        waited_ms += POLL_INTERVAL_MS;
    }
    if (!reading->data_ready) {
        return ESP_ERR_TIMEOUT;
    }

    esp_err_t err;
    err = read_block16(REG_FIELD_X, &reading->x_raw);
    if (err != ESP_OK) {
        return err;
    }
    err = read_block16(REG_FIELD_Y, &reading->y_raw);
    if (err != ESP_OK) {
        return err;
    }
    err = read_block16(REG_FIELD_Z, &reading->z_raw);
    if (err != ESP_OK) {
        return err;
    }
    err = read_block16(REG_TEMPERATURE, &reading->temp_raw);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t clear = 0;
    (void)reg_read(REG_STATUS, &clear, 1);

    reading->x_mt = reading->x_raw * FIELD_SCALE_MT;
    reading->y_mt = reading->y_raw * FIELD_SCALE_MT;
    reading->z_mt = reading->z_raw * FIELD_SCALE_MT;
    reading->temp_c = reading->temp_raw * TEMP_SCALE_C;

    float heading = atan2f(reading->y_mt, reading->x_mt) * 57.29578f;
    if (heading < 0.0f) {
        heading += 360.0f;
    }
    reading->heading_deg = heading;
    reading->magnitude_mt = sqrtf(reading->x_mt * reading->x_mt +
                                  reading->y_mt * reading->y_mt +
                                  reading->z_mt * reading->z_mt);
    return err;
}

void app_main(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_TMAG3001_SDA_GPIO,
        .scl_io_num = CONFIG_TMAG3001_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_TMAG3001_I2C_ADDR,
        .scl_speed_hz = CONFIG_TMAG3001_I2C_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config,
                                              &dev_handle));
    ESP_LOGI(TAG, "TMAG3001 ready: addr 0x%02X, SDA GPIO %d, SCL GPIO %d",
             CONFIG_TMAG3001_I2C_ADDR, CONFIG_TMAG3001_SDA_GPIO,
             CONFIG_TMAG3001_SCL_GPIO);

    ESP_ERROR_CHECK(reg_write(REG_DEVICE_CONFIG, CONFIG_SOFTWARE_RESET));
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(reg_write(REG_DEVICE_CONFIG, CONFIG_TEMP_SENSOR_ENABLE));
    ESP_ERROR_CHECK(reg_write(REG_MEASUREMENT_CONFIG, measurement_config()));

    while (1) {
        tmag3001_reading_t reading;
        esp_err_t err = read_reading(&reading);
        if (err == ESP_ERR_TIMEOUT) {
            ESP_LOGW(TAG, "TMAG3001 data-ready timeout");
            vTaskDelay(pdMS_TO_TICKS(CONFIG_TMAG3001_POLL_MS));
            continue;
        }
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "TMAG3001 read failed: %s", esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(CONFIG_TMAG3001_POLL_MS));
            continue;
        }
        ESP_LOGI(TAG,
                 "x=%.3f mT y=%.3f mT z=%.3f mT | raw x=%d y=%d z=%d | "
                 "heading=%.1f deg mag=%.3f mT temp=%.2f C",
                 reading.x_mt, reading.y_mt, reading.z_mt, reading.x_raw,
                 reading.y_raw, reading.z_raw, reading.heading_deg,
                 reading.magnitude_mt, reading.temp_c);
        if (reading.saturated) {
            ESP_LOGW(TAG, "Magnetic saturation flag set");
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_TMAG3001_POLL_MS));
    }
}
