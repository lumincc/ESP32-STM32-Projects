#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "soc/soc_caps.h"

static const char *TAG = "adc";

#if CONFIG_ADC_GPIO == 1
#define ADC_UNIT ADC_UNIT_1
#define ADC_CHANNEL ADC_CHANNEL_0
#else
#error "Only GPIO 1 (ADC1 channel 0) is wired up in this instance"
#endif

static bool calibration_init(adc_cali_handle_t *out_handle)
{
    adc_cali_handle_t handle = NULL;
    esp_err_t ret = ESP_FAIL;
    bool calibrated = false;

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_config = {
        .unit_id = ADC_UNIT,
        .chan = ADC_CHANNEL,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ret = adc_cali_create_scheme_curve_fitting(&cali_config, &handle);
    if (ret == ESP_OK) {
        calibrated = true;
    }
#endif
#if ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    if (!calibrated) {
        adc_cali_line_fitting_config_t cali_config = {
            .unit_id = ADC_UNIT,
            .atten = ADC_ATTEN_DB_12,
            .bitwidth = ADC_BITWIDTH_DEFAULT,
        };
        ret = adc_cali_create_scheme_line_fitting(&cali_config, &handle);
        if (ret == ESP_OK) {
            calibrated = true;
        }
    }
#endif
    *out_handle = handle;
    if (calibrated) {
        ESP_LOGI(TAG, "ADC calibration ready");
    } else {
        ESP_LOGW(TAG, "eFuse not burnt, skip software calibration");
    }
    return calibrated;
}

void app_main(void)
{
    adc_oneshot_unit_handle_t adc_handle;
    adc_oneshot_unit_init_cfg_t init_config = {
        .unit_id = ADC_UNIT,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config, &adc_handle));

    adc_oneshot_chan_cfg_t chan_config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_handle, ADC_CHANNEL,
                                               &chan_config));

    adc_cali_handle_t cali_handle = NULL;
    bool calibrated = calibration_init(&cali_handle);

    ESP_LOGI(TAG, "Reading GPIO %d (ADC%d channel %d) every %d ms",
             CONFIG_ADC_GPIO, ADC_UNIT + 1, ADC_CHANNEL,
             CONFIG_ADC_INTERVAL_MS);

    while (1) {
        int raw = 0;
        ESP_ERROR_CHECK(adc_oneshot_read(adc_handle, ADC_CHANNEL, &raw));
        if (calibrated) {
            int voltage_mv = 0;
            ESP_ERROR_CHECK(adc_cali_raw_to_voltage(cali_handle, raw,
                                                    &voltage_mv));
            ESP_LOGI(TAG, "GPIO %d: raw %d, %d mV", CONFIG_ADC_GPIO, raw,
                     voltage_mv);
        } else {
            ESP_LOGI(TAG, "GPIO %d: raw %d (uncalibrated)",
                     CONFIG_ADC_GPIO, raw);
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_ADC_INTERVAL_MS));
    }
}
