#include <string.h>

#include "esp_log.h"
#include "sdkconfig.h"
#include "sx1262.h"

static const char *TAG = "lora_receiver";

extern void sx1262_rx_poll(sx1262_t *dev, uint8_t *out, uint8_t *out_len);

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

    uint8_t buf[64];
    uint8_t len = 0;
    while (1) {
        sx1262_rx_poll(&dev, buf, &len);
        if (len > 0) {
            ESP_LOGI(TAG, "RX: %.*s", len, buf);
        }
    }
}
