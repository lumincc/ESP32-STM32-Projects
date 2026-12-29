#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "usb_numpad";

/* 5 rows x 4 columns = 20 matrix positions; 17 of them are keys
 * (the last column row 4 position is the Enter key area). */
#define NUMPAD_ROWS 5
#define NUMPAD_COLS 4
#define NUMPAD_KEYS 17

/* HID keycodes for the numpad, row-major: 7 8 9 / 4 5 6 / 1 2 3 /
 * 0 . Enter / NumLock / + / - */
static const uint8_t keycode_map[NUMPAD_ROWS][NUMPAD_COLS] = {
    {0x47, 0x48, 0x49, 0x4B}, /* 7 8 9 + */
    {0x44, 0x45, 0x46, 0x4C}, /* 4 5 6 - */
    {0x41, 0x42, 0x43, 0x4A}, /* 1 2 3 . */
    {0x4A, 0x4B, 0x4C, 0x4D}, /* 0 unused unused unused (unused) */
    {0x53, 0x00, 0x00, 0x00}, /* NumLock */
};

static const uint8_t key_label[NUMPAD_ROWS][NUMPAD_COLS] = {
    {'7', '8', '9', '+'},
    {'4', '5', '6', '-'},
    {'1', '2', '3', '.'},
    {'0', '-', '+', '*'},
    {'N', 0, 0, 0},
};

#define RESOLUTION_HZ 10000000
#define TICKS_PER_US (RESOLUTION_HZ / 1000000)

static const rmt_symbol_word_t led_zero = {
    .level0 = 1,
    .duration0 = 3 * TICKS_PER_US,
    .level1 = 0,
    .duration1 = 9 * TICKS_PER_US,
};
static const rmt_symbol_word_t led_one = {
    .level0 = 1,
    .duration0 = 9 * TICKS_PER_US,
    .level1 = 0,
    .duration1 = 3 * TICKS_PER_US,
};
static const rmt_symbol_word_t led_reset = {
    .level0 = 0,
    .duration0 = 25 * TICKS_PER_US,
    .level1 = 0,
    .duration1 = 25 * TICKS_PER_US,
};

static size_t led_encoder_callback(const void *data, size_t data_size,
                                   size_t symbols_written, size_t symbols_free,
                                   rmt_symbol_word_t *symbols, bool *done,
                                   void *arg)
{
    (void)arg;
    if (symbols_free < 8) {
        return 0;
    }
    size_t data_pos = symbols_written / 8;
    const uint8_t *data_bytes = (const uint8_t *)data;
    if (data_pos < data_size) {
        size_t symbol_pos = 0;
        for (int bitmask = 0x80; bitmask != 0; bitmask >>= 1) {
            symbols[symbol_pos++] = data_bytes[data_pos] & bitmask
                                       ? led_one
                                       : led_zero;
        }
        return symbol_pos;
    }
    symbols[0] = led_reset;
    *done = true;
    return 1;
}

static rmt_channel_handle_t led_chan;
static rmt_encoder_handle_t led_encoder;

static void leds_show(const bool pressed[NUMPAD_ROWS][NUMPAD_COLS])
{
    uint8_t pixels[NUMPAD_KEYS * 3];
    int led_index = 0;
    for (int r = 0; r < NUMPAD_ROWS; r++) {
        for (int c = 0; c < NUMPAD_COLS; c++) {
            if (keycode_map[r][c] == 0) {
                continue;
            }
            if (pressed[r][c]) {
                pixels[led_index * 3 + 0] = 0;
                pixels[led_index * 3 + 1] = CONFIG_USB_NUMPAD_LED_BRIGHTNESS;
                pixels[led_index * 3 + 2] = 0;
            } else {
                pixels[led_index * 3 + 0] = 0;
                pixels[led_index * 3 + 1] = 0;
                pixels[led_index * 3 + 2] = 0;
            }
            led_index++;
        }
    }
    rmt_transmit_config_t tx_cfg = {.loop_count = 0};
    ESP_ERROR_CHECK(rmt_transmit(led_chan, led_encoder, pixels,
                                 sizeof(pixels), &tx_cfg));
    ESP_ERROR_CHECK(rmt_tx_wait_all_done(led_chan, portMAX_DELAY));
}

static uint8_t nkro_report[3];

static void nkro_update(const bool pressed[NUMPAD_ROWS][NUMPAD_COLS])
{
    memset(nkro_report, 0, sizeof(nkro_report));
    int bit = 0;
    for (int r = 0; r < NUMPAD_ROWS; r++) {
        for (int c = 0; c < NUMPAD_COLS; c++) {
            if (keycode_map[r][c] == 0) {
                continue;
            }
            if (pressed[r][c]) {
                nkro_report[bit / 8] |= (uint8_t)(1u << (bit % 8));
            }
            bit++;
        }
    }
}

static void print_nkro(void)
{
    ESP_LOGI(TAG, "NKRO report: %02X %02X %02X", nkro_report[0],
             nkro_report[1], nkro_report[2]);
}

void app_main(void)
{
    const int rows[NUMPAD_ROWS] = {
        CONFIG_USB_NUMPAD_ROW0_GPIO, CONFIG_USB_NUMPAD_ROW1_GPIO,
        CONFIG_USB_NUMPAD_ROW2_GPIO, CONFIG_USB_NUMPAD_ROW3_GPIO,
        CONFIG_USB_NUMPAD_ROW4_GPIO,
    };
    const int cols[NUMPAD_COLS] = {
        CONFIG_USB_NUMPAD_COL0_GPIO, CONFIG_USB_NUMPAD_COL1_GPIO,
        CONFIG_USB_NUMPAD_COL2_GPIO, 0,
    };
    for (int i = 0; i < NUMPAD_ROWS; i++) {
        ESP_ERROR_CHECK(gpio_set_direction(rows[i], GPIO_MODE_OUTPUT));
        ESP_ERROR_CHECK(gpio_set_level(rows[i], 0));
    }
    for (int i = 0; i < NUMPAD_COLS - 1; i++) {
        ESP_ERROR_CHECK(gpio_set_direction(cols[i], GPIO_MODE_INPUT));
        ESP_ERROR_CHECK(gpio_set_pull_mode(cols[i], GPIO_PULLUP_ONLY));
    }

    rmt_tx_channel_config_t tx_cfg = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .gpio_num = CONFIG_USB_NUMPAD_LED_GPIO,
        .mem_block_symbols = 64,
        .resolution_hz = RESOLUTION_HZ,
        .trans_queue_depth = 4,
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&tx_cfg, &led_chan));
    rmt_simple_encoder_config_t enc_cfg = {
        .callback = led_encoder_callback,
    };
    ESP_ERROR_CHECK(rmt_new_simple_encoder(&enc_cfg, &led_encoder));
    ESP_ERROR_CHECK(rmt_enable(led_chan));

    ESP_LOGI(TAG, "USB numpad (NKRO base, no USB device stack in "
             "ESP-IDF 5.5.6): rows %d %d %d %d %d, cols %d %d %d, "
             "LED GPIO %d",
             rows[0], rows[1], rows[2], rows[3], rows[4], cols[0],
             cols[1], cols[2], CONFIG_USB_NUMPAD_LED_GPIO);

    bool prev[NUMPAD_ROWS][NUMPAD_COLS] = {{0}};
    while (1) {
        bool pressed[NUMPAD_ROWS][NUMPAD_COLS] = {{0}};
        for (int r = 0; r < NUMPAD_ROWS; r++) {
            ESP_ERROR_CHECK(gpio_set_level(rows[r], 1));
            vTaskDelay(pdMS_TO_TICKS(1));
            for (int c = 0; c < NUMPAD_COLS - 1; c++) {
                pressed[r][c] = gpio_get_level(cols[c]) == 0;
            }
            ESP_ERROR_CHECK(gpio_set_level(rows[r], 0));
        }
        bool changed = false;
        for (int r = 0; r < NUMPAD_ROWS; r++) {
            for (int c = 0; c < NUMPAD_COLS; c++) {
                if (pressed[r][c] != prev[r][c]) {
                    changed = true;
                    if (pressed[r][c] && key_label[r][c] != 0) {
                        ESP_LOGI(TAG, "Key %c (row %d, col %d) pressed",
                                 key_label[r][c], r, c);
                    }
                }
                prev[r][c] = pressed[r][c];
            }
        }
        if (changed) {
            nkro_update(pressed);
            print_nkro();
            leds_show(pressed);
        }
        vTaskDelay(pdMS_TO_TICKS(CONFIG_USB_NUMPAD_SCAN_MS));
    }
}
