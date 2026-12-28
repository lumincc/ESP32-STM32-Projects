#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "tca9555";

#define TIMEOUT_MS 1000
#define REG_INPUT0 0x00
#define REG_OUTPUT0 0x02
#define REG_POLARITY0 0x04
#define REG_CONFIG0 0x06

static i2c_master_dev_handle_t dev_handle;

static esp_err_t reg_write(uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = {reg, value};
    return i2c_master_transmit(dev_handle, buf, sizeof(buf),
                               TIMEOUT_MS / portTICK_PERIOD_MS);
}

static esp_err_t reg_read(uint8_t reg, uint8_t *value)
{
    return i2c_master_transmit_receive(dev_handle, &reg, 1, value, 1,
                                       TIMEOUT_MS / portTICK_PERIOD_MS);
}

static int encoder_delta(int prev, int cur)
{
    static const int8_t table[4][4] = {
        {0, 1, -1, 0},
        {-1, 0, 0, 1},
        {1, 0, 0, -1},
        {0, -1, 1, 0},
    };
    if (prev == cur) {
        return 0;
    }
    int diff = cur ^ prev;
    if (diff == 0x03) {
        return 0;
    }
    return table[prev][cur];
}

void app_main(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_TCA9555_SDA_GPIO,
        .scl_io_num = CONFIG_TCA9555_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_TCA9555_ADDR,
        .scl_speed_hz = CONFIG_TCA9555_I2C_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config,
                                              &dev_handle));

    ESP_ERROR_CHECK(reg_write(REG_POLARITY0, 0x00));
    ESP_ERROR_CHECK(reg_write(REG_OUTPUT0, 0x00));
    ESP_ERROR_CHECK(reg_write(REG_CONFIG0, 0xFF & ~0x04));
    ESP_LOGI(TAG, "TCA9555 ready: addr 0x%02X, SDA GPIO %d, "
             "SCL GPIO %d, %d Hz. P0/P1 encoder inputs, P2 LED",
             CONFIG_TCA9555_ADDR, CONFIG_TCA9555_SDA_GPIO,
             CONFIG_TCA9555_SCL_GPIO,
             CONFIG_TCA9555_I2C_FREQUENCY_HZ);

    int prev_state = 0;
    int count = 0;
    int ticks = 0;
    int report_ms = 0;
    while (1) {
        uint8_t inputs = 0;
        if (reg_read(REG_INPUT0, &inputs) == ESP_OK) {
            int state = inputs & 0x03;
            int delta = encoder_delta(prev_state, state);
            if (delta != 0) {
                count += delta;
                ticks++;
                if (ticks % 10 == 0) {
                    ESP_ERROR_CHECK(reg_write(
                        REG_OUTPUT0,
                        (uint8_t)((count / 10) % 2 ? 0x04 : 0x00)));
                }
            }
            prev_state = state;
        } else {
            ESP_LOGW(TAG, "Input port read failed");
        }
        report_ms += CONFIG_TCA9555_POLL_INTERVAL_MS;
        if (report_ms >= CONFIG_TCA9555_REPORT_INTERVAL_MS) {
            report_ms = 0;
            ESP_LOGI(TAG, "Encoder count %d, state %d", count,
                     prev_state);
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_TCA9555_POLL_INTERVAL_MS));
    }
}
