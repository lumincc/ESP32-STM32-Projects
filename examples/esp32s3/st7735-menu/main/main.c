#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "st7735_menu";

#define WIDTH 128
#define HEIGHT 128

static spi_device_handle_t dev_handle;

static void send_cmd(uint8_t cmd)
{
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_ST7735_DC_GPIO, 0));
    spi_transaction_t trans = {
        .length = 8,
        .tx_buffer = &cmd,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(dev_handle, &trans));
}

static void send_data(const uint8_t *data, size_t len)
{
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_ST7735_DC_GPIO, 1));
    spi_transaction_t trans = {
        .length = len * 8,
        .tx_buffer = data,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(dev_handle, &trans));
}

static void send_cmd_data(uint8_t cmd, const uint8_t *data, size_t len)
{
    send_cmd(cmd);
    send_data(data, len);
}

static void set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t d[4];
    d[0] = (uint8_t)(x0 >> 8);
    d[1] = (uint8_t)x0;
    d[2] = (uint8_t)(x1 >> 8);
    d[3] = (uint8_t)x1;
    send_cmd_data(0x2E, d, 4);
    d[0] = (uint8_t)(y0 >> 8);
    d[1] = (uint8_t)y0;
    d[2] = (uint8_t)(y1 >> 8);
    d[3] = (uint8_t)y1;
    send_cmd_data(0x2F, d, 4);
}

static void init_display(void)
{
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_ST7735_RST_GPIO, 0));
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_ST7735_RST_GPIO, 1));
    vTaskDelay(pdMS_TO_TICKS(10));
    uint8_t sleep_off[1] = {0x11};
    (void)sleep_off;
    uint8_t rgb[1] = {0x05};
    send_cmd_data(0x3A, rgb, 1);
    uint8_t col[4] = {0x00, 0x00, 0x00, (uint8_t)(WIDTH - 1)};
    send_cmd_data(0x2A, col, 4);
    uint8_t row[4] = {0x00, 0x00, 0x00, (uint8_t)(HEIGHT - 1)};
    send_cmd_data(0x2B, row, 4);
    uint8_t pow[1] = {0x00};
    send_cmd_data(0xC0, pow, 1);
    uint8_t pow1[1] = {0xC0};
    send_cmd_data(0xC1, pow1, 1);
    uint8_t pow2[1] = {0x15};
    send_cmd_data(0xC2, pow2, 1);
    uint8_t pow3[1] = {0x00};
    send_cmd_data(0xC3, pow3, 1);
    uint8_t pow4[1] = {0x00};
    send_cmd_data(0xC4, pow4, 1);
    uint8_t pow5[1] = {0x00};
    send_cmd_data(0xC5, pow5, 1);
    send_cmd(0x11);
    send_cmd(0x28);
}

static void draw_fill(uint16_t color)
{
    set_window(0, 0, WIDTH - 1, HEIGHT - 1);
    send_cmd(0x2D);
    static uint8_t buf[WIDTH * 2];
    for (int i = 0; i < WIDTH; i++) {
        buf[2 * i] = (uint8_t)(color >> 8);
        buf[2 * i + 1] = (uint8_t)color;
    }
    for (int y = 0; y < HEIGHT; y++) {
        send_data(buf, sizeof(buf));
    }
}

static void draw_border(uint16_t color)
{
    set_window(0, 0, WIDTH - 1, 0);
    send_cmd(0x2D);
    static uint8_t buf[WIDTH * 2];
    for (int i = 0; i < WIDTH; i++) {
        buf[2 * i] = (uint8_t)(color >> 8);
        buf[2 * i + 1] = (uint8_t)color;
    }
    send_data(buf, sizeof(buf));
    set_window(0, HEIGHT - 1, WIDTH - 1, HEIGHT - 1);
    send_cmd(0x2D);
    send_data(buf, sizeof(buf));
}

static void draw_page(int page, bool dark)
{
    uint16_t bg = dark ? 0x0000 : 0xFFFF;
    uint16_t fg = dark ? 0xFFFF : 0x0000;
    draw_fill(bg);
    draw_border(fg);
    ESP_LOGI(TAG, "Page %d (%s mode)", page, dark ? "dark" : "light");
}

void app_main(void)
{
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = CONFIG_ST7735_MOSI_GPIO,
        .sclk_io_num = CONFIG_ST7735_SCK_GPIO,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = WIDTH * 2,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_cfg,
                                       SPI_DMA_CH_AUTO));
    spi_device_interface_config_t dev_cfg = {
        .mode = 0,
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = CONFIG_ST7735_CLOCK_HZ,
        .spics_io_num = CONFIG_ST7735_CS_GPIO,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_cfg, &dev_handle));

    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_ST7735_DC_GPIO,
                                       GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_ST7735_RST_GPIO,
                                       GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_ST7735_BUTTON_GPIO,
                                       GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_pull_mode(CONFIG_ST7735_BUTTON_GPIO,
                                       GPIO_PULLUP_ONLY));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_ST7735_SWITCH_GPIO,
                                       GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_pull_mode(CONFIG_ST7735_SWITCH_GPIO,
                                       GPIO_PULLUP_ONLY));

    init_display();
    int page = 0;
    bool dark = false;
    bool last_button = true;
    bool last_switch = true;
    draw_page(page, dark);
    while (1) {
        bool button = gpio_get_level(CONFIG_ST7735_BUTTON_GPIO) == 1;
        bool sw = gpio_get_level(CONFIG_ST7735_SWITCH_GPIO) == 1;
        if (!button && last_button) {
            page = (page + 1) % 2;
            draw_page(page, dark);
        }
        if (sw != last_switch) {
            dark = !sw;
            draw_page(page, dark);
        }
        last_button = button;
        last_switch = sw;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
