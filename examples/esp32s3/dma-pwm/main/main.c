#include <string.h>

#include "driver/ledc.h"
#include "esp_adc/adc_continuous.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "soc/soc_caps.h"

static const char *TAG = "dma_pwm";

#define LEDC_TIMER LEDC_TIMER_0
#define LEDC_MODE LEDC_LOW_SPEED_MODE
#define LEDC_CHANNEL LEDC_CHANNEL_0
#define LEDC_DUTY_BITS 13
#define LEDC_MAX_DUTY ((1 << LEDC_DUTY_BITS) - 1)
#define READ_LEN 256

static adc_continuous_handle_t adc_handle;
static TaskHandle_t task_handle;

static bool IRAM_ATTR conv_done_cb(adc_continuous_handle_t handle,
                                   const adc_continuous_evt_data_t *edata,
                                   void *user_data)
{
    (void)handle;
    (void)edata;
    (void)user_data;
    BaseType_t must_yield = pdFALSE;
    vTaskNotifyGiveFromISR(task_handle, &must_yield);
    return must_yield == pdTRUE;
}

void app_main(void)
{
    ledc_timer_config_t timer_cfg = {
        .speed_mode = LEDC_MODE,
        .duty_resolution = LEDC_DUTY_BITS,
        .timer_num = LEDC_TIMER,
        .freq_hz = CONFIG_DMA_PWM_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));
    ledc_channel_config_t chan_cfg = {
        .gpio_num = CONFIG_DMA_PWM_GPIO,
        .speed_mode = LEDC_MODE,
        .channel = LEDC_CHANNEL,
        .timer_sel = LEDC_TIMER,
        .duty = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&chan_cfg));

    adc_continuous_handle_cfg_t adc_cfg = {
        .max_store_buf_size = 1024,
        .conv_frame_size = READ_LEN,
    };
    ESP_ERROR_CHECK(adc_continuous_new_handle(&adc_cfg, &adc_handle));

    adc_continuous_config_t dig_cfg = {
        .sample_freq_hz = CONFIG_DMA_PWM_ADC_FREQ_HZ,
        .conv_mode = ADC_CONV_SINGLE_UNIT_1,
    };
    adc_digi_pattern_config_t pattern = {
        .atten = ADC_ATTEN_DB_12,
        .channel = ADC_CHANNEL_1 & 0x7,
        .unit = ADC_UNIT_1,
        .bit_width = SOC_ADC_DIGI_MAX_BITWIDTH,
    };
    dig_cfg.pattern_num = 1;
    dig_cfg.adc_pattern = &pattern;
    ESP_ERROR_CHECK(adc_continuous_config(adc_handle, &dig_cfg));

    adc_continuous_evt_cbs_t cbs = {
        .on_conv_done = conv_done_cb,
    };
    ESP_ERROR_CHECK(adc_continuous_register_event_callbacks(adc_handle,
                                                          &cbs, NULL));
    ESP_ERROR_CHECK(adc_continuous_start(adc_handle));

    task_handle = xTaskGetCurrentTaskHandle();
    ESP_LOGI(TAG, "PWM GPIO %d at %d Hz, 13-bit; DMA ADC GPIO %d at %d Hz",
             CONFIG_DMA_PWM_GPIO, CONFIG_DMA_PWM_FREQUENCY_HZ,
             CONFIG_DMA_PWM_ADC_GPIO, CONFIG_DMA_PWM_ADC_FREQ_HZ);

    uint8_t result[READ_LEN];
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        uint32_t ret_num = 0;
        esp_err_t ret = adc_continuous_read(adc_handle, result, READ_LEN,
                                           &ret_num, 0);
        if (ret != ESP_OK) {
            continue;
        }
        adc_continuous_data_t parsed[READ_LEN / SOC_ADC_DIGI_RESULT_BYTES];
        uint32_t parsed_num = 0;
        if (adc_continuous_parse_data(adc_handle, result, ret_num, parsed,
                                     &parsed_num) != ESP_OK) {
            continue;
        }
        uint32_t sum = 0;
        int count = 0;
        for (uint32_t i = 0; i < parsed_num; i++) {
            if (parsed[i].valid) {
                sum += parsed[i].raw_data;
                count++;
            }
        }
        if (count == 0) {
            continue;
        }
        uint32_t avg = sum / count;
        uint32_t duty = (uint32_t)((uint64_t)avg * LEDC_MAX_DUTY /
                                   ((1 << SOC_ADC_DIGI_MAX_BITWIDTH) - 1));
        if (duty > LEDC_MAX_DUTY) {
            duty = LEDC_MAX_DUTY;
        }
        ESP_ERROR_CHECK(ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, duty));
        ESP_ERROR_CHECK(ledc_update_duty(LEDC_MODE, LEDC_CHANNEL));
        ESP_LOGI(TAG, "ADC avg %u -> PWM duty %u/%d", avg, duty,
                 LEDC_MAX_DUTY);
    }
}
