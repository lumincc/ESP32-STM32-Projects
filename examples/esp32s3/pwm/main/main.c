#include "driver/ledc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "pwm";

#define LEDC_TIMER LEDC_TIMER_0
#define LEDC_MODE LEDC_LOW_SPEED_MODE
#define LEDC_CHANNEL LEDC_CHANNEL_0
#define LEDC_DUTY_RES LEDC_TIMER_13_BIT
#define LEDC_MAX_DUTY (1 << 13) /* 8192 */
#define STEP 128

void app_main(void)
{
    ledc_timer_config_t timer_config = {
        .speed_mode = LEDC_MODE,
        .duty_resolution = LEDC_DUTY_RES,
        .timer_num = LEDC_TIMER,
        .freq_hz = CONFIG_PWM_FREQUENCY_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_config));

    ledc_channel_config_t channel_config = {
        .speed_mode = LEDC_MODE,
        .channel = LEDC_CHANNEL,
        .timer_sel = LEDC_TIMER,
        .intr_type = LEDC_INTR_DISABLE,
        .gpio_num = CONFIG_PWM_GPIO,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel_config));

    ESP_LOGI(TAG, "Breathing LED on GPIO %d, %d Hz, 13-bit duty",
             CONFIG_PWM_GPIO, CONFIG_PWM_FREQUENCY_HZ);

    int duty = 0;
    int direction = 1;
    while (1) {
        ESP_ERROR_CHECK(ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, duty));
        ESP_ERROR_CHECK(ledc_update_duty(LEDC_MODE, LEDC_CHANNEL));
        ESP_LOGI(TAG, "Duty %d/%d (%d%%)", duty, LEDC_MAX_DUTY,
                 duty * 100 / LEDC_MAX_DUTY);
        duty += direction * STEP;
        if (duty >= LEDC_MAX_DUTY) {
            duty = LEDC_MAX_DUTY - 1;
            direction = -1;
        } else if (duty <= 0) {
            duty = 0;
            direction = 1;
        }
        vTaskDelay(pdMS_TO_TICKS(15));
    }
}
