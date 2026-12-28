#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "blink";

void app_main(void)
{
    ESP_LOGI(TAG, "Configuring GPIO %d, period %d ms", CONFIG_BLINK_GPIO, CONFIG_BLINK_PERIOD_MS);

    gpio_reset_pin(CONFIG_BLINK_GPIO);
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_BLINK_GPIO, GPIO_MODE_OUTPUT));

    int level = 0;
    while (1) {
        ESP_ERROR_CHECK(gpio_set_level(CONFIG_BLINK_GPIO, level));
        ESP_LOGI(TAG, "GPIO %d -> %s (level %d)", CONFIG_BLINK_GPIO,
                 level ? "ON" : "OFF", level);
        level = !level;
        vTaskDelay(CONFIG_BLINK_PERIOD_MS / portTICK_PERIOD_MS);
    }
}
