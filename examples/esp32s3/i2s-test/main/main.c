#include <stdint.h>
#include <string.h>

#include "driver/i2s_std.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "i2s_test";

#define BUFF_SIZE 2048

static i2s_chan_handle_t tx_chan, rx_chan;

static void init_duplex(void)
{
    i2s_chan_config_t chan_cfg =
        I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx_chan, &rx_chan));

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(
            CONFIG_I2S_TEST_SAMPLE_RATE_HZ),
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .bclk = CONFIG_I2S_TEST_BCLK_GPIO,
            .ws = CONFIG_I2S_TEST_WS_GPIO,
            .dout = CONFIG_I2S_TEST_DOUT_GPIO,
            .din = CONFIG_I2S_TEST_DIN_GPIO,
            .invert_flags = {
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_chan, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx_chan, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(tx_chan));
    ESP_ERROR_CHECK(i2s_channel_enable(rx_chan));
}

void app_main(void)
{
    init_duplex();
    ESP_LOGI(TAG, "I2S duplex: BCLK %d, WS %d, DOUT %d, DIN %d, %d Hz",
             CONFIG_I2S_TEST_BCLK_GPIO, CONFIG_I2S_TEST_WS_GPIO,
             CONFIG_I2S_TEST_DOUT_GPIO, CONFIG_I2S_TEST_DIN_GPIO,
             CONFIG_I2S_TEST_SAMPLE_RATE_HZ);

    int16_t test_pattern[256];
    for (int i = 0; i < 256; i++) {
        test_pattern[i] = (int16_t)(i * 257);
    }
    uint8_t w_buf[BUFF_SIZE];
    memcpy(w_buf, test_pattern, sizeof(test_pattern));
    uint8_t r_buf[BUFF_SIZE] = {0};
    size_t w_bytes = 0, r_bytes = 0;

    int64_t start = esp_timer_get_time();
    int matches = 0, frames = 0;
    while (esp_timer_get_time() - start < CONFIG_I2S_TEST_SELF_TEST_MS *
                                         1000) {
        ESP_ERROR_CHECK(i2s_channel_write(tx_chan, w_buf, BUFF_SIZE,
                                          &w_bytes, 1000));
        if (i2s_channel_read(rx_chan, r_buf, BUFF_SIZE, &r_bytes,
                             1000) == ESP_OK && r_bytes >= 8) {
            int16_t got = (int16_t)(r_buf[0] | (r_buf[1] << 8));
            if (got == test_pattern[0]) {
                matches++;
            }
            frames++;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    ESP_LOGI(TAG, "Self-test: %d/%d frames matched (DOUT shorted to DIN)",
             matches, frames);
    if (frames == 0 || matches == 0) {
        ESP_LOGW(TAG, "Self-test inconclusive: no matching frames; "
                  "check DOUT-DIN short");
    }
    while (1) {
        ESP_ERROR_CHECK(i2s_channel_write(tx_chan, w_buf, BUFF_SIZE,
                                          &w_bytes, 1000));
        if (i2s_channel_read(rx_chan, r_buf, BUFF_SIZE, &r_bytes,
                             1000) == ESP_OK) {
            ESP_LOGI(TAG, "Read %d bytes, first sample %d",
                     (int)r_bytes,
                     r_bytes >= 2
                         ? (int16_t)(r_buf[0] | (r_buf[1] << 8))
                         : 0);
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}
