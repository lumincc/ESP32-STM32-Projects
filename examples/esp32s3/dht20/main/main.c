#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "dht20";

#define TIMEOUT_MS 1000

static i2c_master_dev_handle_t dev_handle;

static esp_err_t dht20_read(float *humidity, float *temp_c)
{
    uint8_t trigger = 0x2C;
    esp_err_t ret = i2c_master_transmit(dev_handle, &trigger, 1,
                                        TIMEOUT_MS / portTICK_PERIOD_MS);
    if (ret != ESP_OK) {
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
    uint8_t data[6] = {0};
    ret = i2c_master_transmit_receive(dev_handle, NULL, 0, data,
                                      sizeof(data),
                                      TIMEOUT_MS / portTICK_PERIOD_MS);
    if (ret != ESP_OK) {
        return ret;
    }
    uint16_t h_raw = (uint16_t)data[0] << 8 | data[1];
    uint16_t t_raw = (uint16_t)data[2] << 8 | data[3];
    *humidity = (float)h_raw / 65535.0f * 100.0f;
    *temp_c = (float)t_raw / 65535.0f * 200.0f - 50.0f;
    return ESP_OK;
}

static void sample_task(void *param)
{
    (void)param;
    while (1) {
        float humidity, temp_c;
        if (dht20_read(&humidity, &temp_c) == ESP_OK) {
            ESP_LOGI(TAG, "DHT20: humidity %.1f%%, temp %.1f C",
                     humidity, temp_c);
        } else {
            ESP_LOGW(TAG, "DHT20 read failed");
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_DHT20_SAMPLE_INTERVAL_MS));
    }
}

void app_main(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_DHT20_SDA_GPIO,
        .scl_io_num = CONFIG_DHT20_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_DHT20_I2C_ADDR,
        .scl_speed_hz = CONFIG_DHT20_I2C_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config,
                                              &dev_handle));
    ESP_LOGI(TAG, "DHT20 ready: addr 0x%02X, SDA GPIO %d, SCL GPIO %d",
             CONFIG_DHT20_I2C_ADDR, CONFIG_DHT20_SDA_GPIO,
             CONFIG_DHT20_SCL_GPIO);
    xTaskCreate(sample_task, "dht20_sample", 4096, NULL, 5, NULL);
}
