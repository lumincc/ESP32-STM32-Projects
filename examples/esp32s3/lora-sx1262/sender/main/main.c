#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "sx1262.h"

static const char *TAG = "lora_sender";

void app_main(void)
{
    sx1262_cfg_t cfg = {
        .sck = CONFIG_LORA_SCK_GPIO,
        .mosi = CONFIG_LORA_MOSI_GPIO,
        .miso = CONFIG_LORA_MISO_GPIO,
        .cs = CONFIG_LORA_CS_GPIO,
        .reset = CONFIG_LORA_RESET_GPIO,
        .busy = CONFIG_LORA_BUSY_GPIO,
        .dio1 = CONFIG_LORA_DIO1_GPIO,
        .freq_mhz = CONFIG_LORA_FREQ_MHZ,
    };
    sx1262_t dev;
    sx1262_init(&dev, &cfg);

    int count = 0;
    while (1) {
        char msg[32];
        snprintf(msg, sizeof(msg), "hello %d", count++);
        sx1262_tx(&dev, (const uint8_t *)msg, strlen(msg));
        ESP_LOGI(TAG, "TX %s", msg);
        vTaskDelay(pdMS_TO_TICKS(CONFIG_LORA_TX_INTERVAL_MS));
    }
}
