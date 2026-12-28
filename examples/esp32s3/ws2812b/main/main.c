#include <math.h>
#include <string.h>

#include "driver/rmt_tx.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "ws2812b";

/* WS2812B bit timings at 10 MHz resolution (1 tick = 0.1 us):
 * '0' = 0.3 us high, 0.9 us low; '1' = 0.9 us high, 0.3 us low.
 * Data order is G7..G0, R7..R0, B7..B0 (MSB first). */

#define RESOLUTION CONFIG_WS2812B_RESOLUTION_HZ
#define TICKS_PER_US (RESOLUTION / 1000000)

static const rmt_symbol_word_t ws2812_zero = {
    .level0 = 1,
    .duration0 = 3 * TICKS_PER_US,
    .level1 = 0,
    .duration1 = 9 * TICKS_PER_US,
};
static const rmt_symbol_word_t ws2812_one = {
    .level0 = 1,
    .duration0 = 9 * TICKS_PER_US,
    .level1 = 0,
    .duration1 = 3 * TICKS_PER_US,
};
static const rmt_symbol_word_t ws2812_reset = {
    .level0 = 0,
    .duration0 = 25 * TICKS_PER_US,
    .level1 = 0,
    .duration1 = 25 * TICKS_PER_US,
};

static size_t encoder_callback(const void *data, size_t data_size,
                              size_t symbols_written, size_t symbols_free,
                              rmt_symbol_word_t *symbols, bool *done,
                              void *arg)
{
    (void)arg;
    if (symbols_free < 8) {
        return 0;
    }
    size_t data_pos = symbols_written / 8;
    uint8_t *data_bytes = (uint8_t *)data;
    if (data_pos < data_size) {
        size_t symbol_pos = 0;
        for (int bitmask = 0x80; bitmask != 0; bitmask >>= 1) {
            symbols[symbol_pos++] = data_bytes[data_pos] & bitmask
                                       ? ws2812_one
                                       : ws2812_zero;
        }
        return symbol_pos;
    }
    symbols[0] = ws2812_reset;
    *done = true;
    return 1;
}

void app_main(void)
{
    rmt_channel_handle_t chan = NULL;
    rmt_tx_channel_config_t tx_cfg = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .gpio_num = CONFIG_WS2812B_GPIO,
        .mem_block_symbols = 64,
        .resolution_hz = RESOLUTION,
        .trans_queue_depth = 4,
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&tx_cfg, &chan));

    rmt_encoder_handle_t encoder = NULL;
    rmt_simple_encoder_config_t enc_cfg = {
        .callback = encoder_callback,
    };
    ESP_ERROR_CHECK(rmt_new_simple_encoder(&enc_cfg, &encoder));
    ESP_ERROR_CHECK(rmt_enable(chan));

    ESP_LOGI(TAG, "WS2812B: GPIO %d, %d LEDs, %d Hz resolution, "
             "frame %d ms. Order G,R,B MSB-first",
             CONFIG_WS2812B_GPIO, CONFIG_WS2812B_LED_COUNT,
             RESOLUTION, CONFIG_WS2812B_FRAME_MS);

    uint8_t pixels[CONFIG_WS2812B_LED_COUNT * 3];
    rmt_transmit_config_t tx_cfg_out = {
        .loop_count = 0,
    };
    float offset = 0.0f;
    while (1) {
        for (int led = 0; led < CONFIG_WS2812B_LED_COUNT; led++) {
            float angle = offset + led * 0.3f;
            float off = (float)M_PI * 2.0f / 3.0f;
            /* GRB order: store green, red, blue. */
            pixels[led * 3 + 0] =
                (uint8_t)(sinf(angle + off) * 127.0f + 128.0f);
            pixels[led * 3 + 1] =
                (uint8_t)(sinf(angle) * 127.0f + 128.0f);
            pixels[led * 3 + 2] =
                (uint8_t)(sinf(angle + off * 2.0f) * 127.0f + 128.0f);
        }
        ESP_ERROR_CHECK(rmt_transmit(chan, encoder, pixels,
                                     sizeof(pixels), &tx_cfg_out));
        ESP_ERROR_CHECK(rmt_tx_wait_all_done(chan, portMAX_DELAY));
        offset += 0.02f;
        if (offset > 2.0f * (float)M_PI) {
            offset -= 2.0f * (float)M_PI;
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_WS2812B_FRAME_MS));
    }
}
