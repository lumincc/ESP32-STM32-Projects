#include <math.h>

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "soc/soc_caps.h"

static const char *TAG = "adc_ntc";

#define ADC_UNIT ADC_UNIT_1
#define ADC_CHANNEL ADC_CHANNEL_1
#define VREF_MV 3300.0f
#define R_FIXED_OHM 10000.0f
#define R0_OHM 10000.0f
#define T0_K 298.15f
#define B_COEFF 3950.0f

static float voltage_to_temp_c(int voltage_mv)
{
    float v = (float)voltage_mv / VREF_MV;
    if (v <= 0.0f || v >= 1.0f) {
        return -999.0f;
    }
    float r_ntc = R_FIXED_OHM * v / (1.0f - v);
    float inv_t = 1.0f / T0_K + logf(r_ntc / R0_OHM) / B_COEFF;
    return 1.0f / inv_t - 273.15f;
}

static bool calibration_init(adc_cali_handle_t *out_handle)
{
    adc_cali_handle_t handle = NULL;
    bool calibrated = false;
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_config = {
        .unit_id = ADC_UNIT,
        .chan = ADC_CHANNEL,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_config, &handle) ==
        ESP_OK) {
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
        if (adc_cali_create_scheme_line_fitting(&cali_config, &handle) ==
            ESP_OK) {
            calibrated = true;
        }
    }
#endif
    *out_handle = handle;
    if (!calibrated) {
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

    ESP_LOGI(TAG, "Reading GPIO %d (ADC1 channel %d, 11 dB) every %d ms",
             CONFIG_ADC_NTC_GPIO, ADC_CHANNEL,
             CONFIG_ADC_NTC_INTERVAL_MS);
    while (1) {
        int raw = 0;
        ESP_ERROR_CHECK(adc_oneshot_read(adc_handle, ADC_CHANNEL, &raw));
        int voltage_mv = calibrated
                            ? 0
                            : (raw * 3300) / ((1 << 12) - 1);
        if (calibrated) {
            ESP_ERROR_CHECK(adc_cali_raw_to_voltage(cali_handle, raw,
                                                    &voltage_mv));
        }
        float temp = voltage_to_temp_c(voltage_mv);
        ESP_LOGI(TAG, "GPIO %d: raw %d, %d mV, temp %.1f C",
                 CONFIG_ADC_NTC_GPIO, raw, voltage_mv, temp);
        vTaskDelay(pdMS_TO_TICKS(CONFIG_ADC_NTC_INTERVAL_MS));
    }
}
