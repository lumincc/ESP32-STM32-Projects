#include <stdint.h>

#include "driver/twai.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "jk-bms-can";

static uint16_t be16(const uint8_t *data, int offset)
{
    return (uint16_t)data[offset] << 8 | data[offset + 1];
}

static void log_frame(const twai_message_t *msg)
{
    ESP_LOGI(TAG, "CAN id 0x%03X dlc %d flags 0x%X data %02X %02X "
             "%02X %02X %02X %02X %02X %02X",
             msg->identifier, msg->data_length_code, msg->flags,
             msg->data[0], msg->data[1], msg->data[2], msg->data[3],
             msg->data[4], msg->data[5], msg->data[6], msg->data[7]);

    if (msg->identifier == 0x0500 && msg->data_length_code >= 6) {
        ESP_LOGI(TAG, "  BMS: state %d, voltage %.2f V, current "
                 "%.2f A, SOC %d%%",
                 msg->data[0], be16(msg->data, 1) / 100.0f,
                 (int16_t)be16(msg->data, 3) / 100.0f, msg->data[5]);
    } else if (msg->identifier >= 0x0501 && msg->identifier <= 0x0509 &&
               msg->data_length_code >= 6) {
        int first_cell = (int)(msg->identifier - 0x0501) * 3 + 1;
        for (int i = 0; i < 3; i++) {
            ESP_LOGI(TAG, "  Cell %d: %.3f V", first_cell + i,
                     be16(msg->data, i * 2) / 1000.0f);
        }
    }
}

static twai_timing_config_t timing_for(int kbps)
{
    if (kbps == 500) {
        return (twai_timing_config_t) TWAI_TIMING_CONFIG_500KBITS();
    }
    if (kbps == 250) {
        return (twai_timing_config_t) TWAI_TIMING_CONFIG_250KBITS();
    }
    if (kbps == 100) {
        return (twai_timing_config_t) TWAI_TIMING_CONFIG_100KBITS();
    }
    return (twai_timing_config_t) TWAI_TIMING_CONFIG_125KBITS();
}

void app_main(void)
{
    twai_general_config_t g_config = TWAI_GENERAL_CONFIG_DEFAULT(
        CONFIG_JK_BMS_TX_GPIO, CONFIG_JK_BMS_RX_GPIO,
        TWAI_MODE_LISTEN_ONLY);
    twai_timing_config_t t_config = timing_for(CONFIG_JK_BMS_BITRATE);
    twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    ESP_ERROR_CHECK(twai_driver_install(&g_config, &t_config,
                                       &f_config));
    ESP_ERROR_CHECK(twai_start());
    ESP_LOGI(TAG, "JK BMS CAN listen-only: TX GPIO %d, RX GPIO %d, "
             "%d kbps, accept-all filter",
             CONFIG_JK_BMS_TX_GPIO, CONFIG_JK_BMS_RX_GPIO,
             CONFIG_JK_BMS_BITRATE);

    while (1) {
        twai_message_t msg = {0};
        if (twai_receive(&msg, pdMS_TO_TICKS(100)) == ESP_OK) {
            log_frame(&msg);
        }
    }
}
