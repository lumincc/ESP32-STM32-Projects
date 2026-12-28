#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "gray-track-car";

#define LEDC_MODE LEDC_LOW_SPEED_MODE
#define LEDC_MAX_DUTY (1 << 13)

typedef enum {
    STATE_STOP = 0,
    STATE_FORWARD,
    STATE_LEFT,
    STATE_RIGHT,
    STATE_LEFT_HARD,
    STATE_RIGHT_HARD,
} track_state_t;

static const char *state_name(track_state_t state)
{
    switch (state) {
    case STATE_STOP: return "STOP";
    case STATE_FORWARD: return "FORWARD";
    case STATE_LEFT: return "LEFT";
    case STATE_RIGHT: return "RIGHT";
    case STATE_LEFT_HARD: return "LEFT_HARD";
    case STATE_RIGHT_HARD: return "RIGHT_HARD";
    default: return "?";
    }
}

static void ledc_init(int timer, int channel, int gpio)
{
    ledc_timer_config_t timer_cfg = {
        .speed_mode = LEDC_MODE,
        .duty_resolution = LEDC_TIMER_13_BIT,
        .timer_num = timer,
        .freq_hz = CONFIG_MOTOR_PWM_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));
    ledc_channel_config_t chan_cfg = {
        .speed_mode = LEDC_MODE,
        .channel = channel,
        .timer_sel = timer,
        .intr_type = LEDC_INTR_DISABLE,
        .gpio_num = gpio,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&chan_cfg));
}

static void set_motor(int channel, int duty)
{
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_MODE, channel, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_MODE, channel));
}

static void drive(track_state_t state)
{
    static const int duty_table[6][2] = {
        {0, 0}, {4096, 4096}, {2048, 4096}, {4096, 2048},
        {1024, 4096}, {4096, 1024},
    };
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_MOTOR_IN1_GPIO, 1));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_MOTOR_IN2_GPIO, 0));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_MOTOR_IN3_GPIO, 1));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_MOTOR_IN4_GPIO, 0));
    set_motor(LEDC_CHANNEL_0, duty_table[state][0]);
    set_motor(LEDC_CHANNEL_1, duty_table[state][1]);
}

static track_state_t decide(const bool on_line[5])
{
    int left = on_line[0] + on_line[1];
    int mid = on_line[2];
    int right = on_line[3] + on_line[4];
    if (left == 0 && mid == 0 && right == 0) {
        return STATE_STOP;
    }
    if (mid) {
        return STATE_FORWARD;
    }
    if (left == 2) {
        return STATE_LEFT_HARD;
    }
    if (right == 2) {
        return STATE_RIGHT_HARD;
    }
    if (left) {
        return STATE_LEFT;
    }
    if (right) {
        return STATE_RIGHT;
    }
    return STATE_STOP;
}

void app_main(void)
{
    int sensors[5] = {
        CONFIG_GRAY_D1_GPIO, CONFIG_GRAY_D2_GPIO,
        CONFIG_GRAY_D3_GPIO, CONFIG_GRAY_D4_GPIO,
        CONFIG_GRAY_D5_GPIO,
    };
    for (int i = 0; i < 5; i++) {
        ESP_ERROR_CHECK(gpio_set_direction(sensors[i], GPIO_MODE_INPUT));
        ESP_ERROR_CHECK(gpio_set_pull_mode(sensors[i], GPIO_PULLUP_ONLY));
    }
    int ins[4] = {
        CONFIG_MOTOR_IN1_GPIO, CONFIG_MOTOR_IN2_GPIO,
        CONFIG_MOTOR_IN3_GPIO, CONFIG_MOTOR_IN4_GPIO,
    };
    for (int i = 0; i < 4; i++) {
        ESP_ERROR_CHECK(gpio_set_direction(ins[i], GPIO_MODE_OUTPUT));
    }
    ledc_init(LEDC_TIMER_0, LEDC_CHANNEL_0, CONFIG_MOTOR_ENA_GPIO);
    ledc_init(LEDC_TIMER_1, LEDC_CHANNEL_1, CONFIG_MOTOR_ENB_GPIO);

    ESP_LOGI(TAG, "Gray track car: D1..D5 GPIO %d %d %d %d %d, "
             "ENA GPIO %d, IN1 GPIO %d, IN2 GPIO %d, ENB GPIO %d, "
             "IN3 GPIO %d, IN4 GPIO %d, PWM %d Hz. LOW = on line",
             sensors[0], sensors[1], sensors[2], sensors[3],
             sensors[4], CONFIG_MOTOR_ENA_GPIO,
             CONFIG_MOTOR_IN1_GPIO, CONFIG_MOTOR_IN2_GPIO,
             CONFIG_MOTOR_ENB_GPIO, CONFIG_MOTOR_IN3_GPIO,
             CONFIG_MOTOR_IN4_GPIO, CONFIG_MOTOR_PWM_HZ);

    track_state_t prev = STATE_STOP;
    while (1) {
        bool on_line[5];
        for (int i = 0; i < 5; i++) {
            on_line[i] = gpio_get_level(sensors[i]) == 0;
        }
        track_state_t state = decide(on_line);
        if (state != prev) {
            drive(state);
            ESP_LOGI(TAG, "State %s: on_line %d%d%d%d%d",
                     state_name(state), on_line[0], on_line[1],
                     on_line[2], on_line[3], on_line[4]);
            prev = state;
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_TRACK_POLL_MS));
    }
}
