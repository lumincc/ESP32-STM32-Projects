#include <stdint.h>

#include "driver/gpio.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_ssd1306.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "hub75";

#define WIDTH 128
#define HEIGHT 64
#define DATA_PINS 16

static esp_lcd_panel_handle_t panel;

static void draw_pattern(int phase)
{
    static uint8_t fb[WIDTH * HEIGHT];
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            fb[y * WIDTH + x] =
                ((x + phase) % 16 == 0 || (y + phase) % 16 == 0) ? 1 : 0;
        }
    }
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, 0, 0, WIDTH, HEIGHT,
                                              fb));
}

void app_main(void)
{
    int data_gpios[DATA_PINS];
    for (int i = 0; i < DATA_PINS; i++) {
        data_gpios[i] = CONFIG_HUB75_DATA0_GPIO + i;
    }
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_HUB75_CLK_GPIO,
                                       GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_HUB75_LAT_GPIO,
                                       GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_HUB75_OE_GPIO,
                                       GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_HUB75_OE_GPIO, 0));

    esp_lcd_i80_bus_handle_t i80_bus = NULL;
    esp_lcd_i80_bus_config_t bus_config = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .dc_gpio_num = CONFIG_HUB75_CLK_GPIO,
        .wr_gpio_num = CONFIG_HUB75_CLK_GPIO,
        .data_gpio_nums = {
            data_gpios[0], data_gpios[1], data_gpios[2], data_gpios[3],
            data_gpios[4], data_gpios[5], data_gpios[6], data_gpios[7],
            data_gpios[8], data_gpios[9], data_gpios[10], data_gpios[11],
            data_gpios[12], data_gpios[13], data_gpios[14], data_gpios[15],
        },
        .bus_width = DATA_PINS,
        .max_transfer_bytes = WIDTH * 64,
        .dma_burst_size = 64,
    };
    ESP_ERROR_CHECK(esp_lcd_new_i80_bus(&bus_config, &i80_bus));

    esp_lcd_panel_io_handle_t io_handle = NULL;
    esp_lcd_panel_io_i80_config_t io_config = {
        .cs_gpio_num = CONFIG_HUB75_LAT_GPIO,
        .pclk_hz = CONFIG_HUB75_PCLK_HZ,
        .trans_queue_depth = 10,
        .dc_levels = {
            .dc_idle_level = 0,
            .dc_cmd_level = 0,
            .dc_dummy_level = 0,
            .dc_data_level = 1,
        },
        .lcd_cmd_bits = 16,
        .lcd_param_bits = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i80(i80_bus, &io_config,
                                             &io_handle));

    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = -1,
        .bits_per_pixel = 1,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_ssd1306(io_handle, &panel_config,
                                              &panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));

    ESP_LOGI(TAG, "HUB75 128x64: CLK GPIO %d, LAT GPIO %d, OE GPIO %d, "
             "DATA0 GPIO %d, %d Hz (target ~488 Hz refresh)",
             CONFIG_HUB75_CLK_GPIO, CONFIG_HUB75_LAT_GPIO,
             CONFIG_HUB75_OE_GPIO, CONFIG_HUB75_DATA0_GPIO,
             CONFIG_HUB75_PCLK_HZ);

    int phase = 0;
    while (1) {
        draw_pattern(phase);
        ESP_LOGI(TAG, "Frame %d drawn", phase);
        phase = (phase + 1) % 4;
        vTaskDelay(pdMS_TO_TICKS(CONFIG_HUB75_REFRESH_MS));
    }
}
