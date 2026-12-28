#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "ds3231";

#define REG_SECONDS 0x00
#define REG_CONTROL 0x08
#define REG_STATUS 0x0A
#define REG_TEMP_MSB 0x0D
#define REG_ALARM1 0x0E
#define REG_ALARM2 0x10
#define REG_DIGITAL_CAL 0x2A
#define REG_HOST_SYNC 0x2B
#define TIMEOUT_MS 1000

static i2c_master_dev_handle_t dev_handle;

static esp_err_t reg_read(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(dev_handle, &reg, 1, data, len,
                                       TIMEOUT_MS / portTICK_PERIOD_MS);
}

static esp_err_t reg_write(uint8_t reg, const uint8_t *data, size_t len)
{
    uint8_t buf[8];
    if (len + 1 > sizeof(buf)) {
        return ESP_ERR_INVALID_ARG;
    }
    buf[0] = reg;
    for (size_t i = 0; i < len; i++) {
        buf[1 + i] = data[i];
    }
    return i2c_master_transmit(dev_handle, buf, len + 1,
                               TIMEOUT_MS / portTICK_PERIOD_MS);
}

static uint8_t bcd(uint8_t v)
{
    return (uint8_t)((v / 10 << 4) | (v % 10));
}

static uint8_t from_bcd(uint8_t v)
{
    return (uint8_t)((v >> 4) * 10 + (v & 0x0F));
}

static void read_time(void)
{
    uint8_t buf[7];
    if (reg_read(REG_SECONDS, buf, sizeof(buf)) != ESP_OK) {
        ESP_LOGW(TAG, "Time read failed");
        return;
    }
    ESP_LOGI(TAG, "%04d-%02d-%02d %02d:%02d:%02d weekday %d",
             2000 + from_bcd(buf[6]), from_bcd(buf[5]), from_bcd(buf[4]),
             from_bcd(buf[2] & 0x3F), from_bcd(buf[1]), from_bcd(buf[0]),
             from_bcd(buf[3]));
}

static float read_temperature(void)
{
    uint8_t buf[2];
    if (reg_read(REG_TEMP_MSB, buf, sizeof(buf)) != ESP_OK) {
        return -999.0f;
    }
    int16_t raw = (int16_t)((uint16_t)buf[0] << 4 | buf[1] >> 4);
    if (raw & 0x800) {
        raw -= 0x1000;
    }
    return raw / 16.0f;
}

void app_main(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_DS3231_SDA_GPIO,
        .scl_io_num = CONFIG_DS3231_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_DS3231_I2C_ADDR,
        .scl_speed_hz = CONFIG_DS3231_I2C_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config,
                                              &dev_handle));
    ESP_LOGI(TAG, "DS3231 ready: addr 0x%02X, SDA GPIO %d, SCL GPIO %d",
             CONFIG_DS3231_I2C_ADDR, CONFIG_DS3231_SDA_GPIO,
             CONFIG_DS3231_SCL_GPIO);

    uint8_t ctrl = 0;
    ESP_ERROR_CHECK(reg_read(REG_CONTROL, &ctrl, 1));
    ctrl |= 0x10;
    ctrl &= ~0x04;
    ctrl &= ~0x03;
    ctrl |= 0x03;
    ESP_ERROR_CHECK(reg_write(REG_CONTROL, &ctrl, 1));

    uint8_t status = 0;
    ESP_ERROR_CHECK(reg_read(REG_STATUS, &status, 1));
    ESP_LOGI(TAG, "Status: OSC flag=%d, temp sensor ready=%d",
             (status & 0x04) != 0, (status & 0x01) != 0);

    uint8_t a1[4] = {bcd(0), bcd(0), 0x04, 0x04};
    ESP_ERROR_CHECK(reg_write(REG_ALARM1, a1, sizeof(a1)));
    uint8_t a2[3] = {bcd(30), 0x04, 0x04};
    ESP_ERROR_CHECK(reg_write(REG_ALARM2, a2, sizeof(a2)));
    uint8_t cal = 0;
    ESP_ERROR_CHECK(reg_read(REG_DIGITAL_CAL, &cal, 1));
    ESP_LOGI(TAG, "Digital calibration byte 0x%02X", cal);
    ESP_LOGI(TAG, "Square wave: 1 Hz (IN1 low, RS1/RS0=11), "
             "32 kHz off (IN1 low)");

    while (1) {
        read_time();
        float temp = read_temperature();
        if (temp > -100.0f) {
            ESP_LOGI(TAG, "Temperature %.1f C", temp);
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_DS3231_PRINT_INTERVAL_MS));
    }
}
