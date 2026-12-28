#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "i2c_scan";

#define SCAN_MIN_ADDR 0x20
#define SCAN_MAX_ADDR 0x7F
#define PROBE_TIMEOUT_MS 50

static void scan_bus(i2c_master_bus_handle_t bus_handle)
{
    int found = 0;
    for (int addr = SCAN_MIN_ADDR; addr <= SCAN_MAX_ADDR; addr++) {
        esp_err_t ret = i2c_master_probe(bus_handle, addr, PROBE_TIMEOUT_MS);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "Found device at 0x%02X", addr);
            found++;
        }
    }
    if (found == 0) {
        ESP_LOGI(TAG, "No devices found in 0x%02X-0x%02X",
                 SCAN_MIN_ADDR, SCAN_MAX_ADDR);
    } else {
        ESP_LOGI(TAG, "Scan complete: %d device(s) found", found);
    }
}

void app_main(void)
{
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_I2C_SDA_GPIO,
        .scl_io_num = CONFIG_I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus_handle;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    ESP_LOGI(TAG, "I2C bus ready: SDA GPIO %d, SCL GPIO %d, %d Hz",
             CONFIG_I2C_SDA_GPIO, CONFIG_I2C_SCL_GPIO,
             CONFIG_I2C_FREQUENCY_HZ);

    while (1) {
        ESP_LOGI(TAG, "Scanning 0x%02X-0x%02X...",
                 SCAN_MIN_ADDR, SCAN_MAX_ADDR);
        scan_bus(bus_handle);
        vTaskDelay(pdMS_TO_TICKS(CONFIG_I2C_SCAN_INTERVAL_MS));
    }
}
