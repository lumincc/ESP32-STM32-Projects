#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "ssd1306";

#define WIDTH CONFIG_SSD1306_WIDTH
#define HEIGHT CONFIG_SSD1306_HEIGHT
#define PAGES (HEIGHT / 8)
#define TIMEOUT_MS 1000

static i2c_master_dev_handle_t dev_handle;
static uint8_t fb[WIDTH * PAGES];

static esp_err_t send_cmds(const uint8_t *cmds, size_t n)
{
    uint8_t buf[64];
    if (n + 1 > sizeof(buf)) {
        return ESP_ERR_INVALID_ARG;
    }
    buf[0] = 0x00;
    memcpy(buf + 1, cmds, n);
    return i2c_master_transmit(dev_handle, buf, n + 1,
                               TIMEOUT_MS / portTICK_PERIOD_MS);
}

static void set_pixel(int x, int y, bool on)
{
    if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) {
        return;
    }
    uint8_t *byte = &fb[(y >> 3) * WIDTH + x];
    if (on) {
        *byte |= (uint8_t)(1u << (y & 7));
    } else {
        *byte &= (uint8_t)~(1u << (y & 7));
    }
}

static void draw_framebuffer(void)
{
    for (int page = 0; page < PAGES; page++) {
        uint8_t cmds[6] = {0x21, 0x00, (uint8_t)(WIDTH - 1),
                           0x22, (uint8_t)page, (uint8_t)(page + 1)};
        (void)send_cmds(cmds, sizeof(cmds));
        uint8_t buf[WIDTH + 1];
        buf[0] = 0x40;
        memcpy(buf + 1, &fb[page * WIDTH], WIDTH);
        ESP_ERROR_CHECK(i2c_master_transmit(dev_handle, buf,
                                            sizeof(buf),
                                            TIMEOUT_MS / portTICK_PERIOD_MS));
    }
}

static void init_display(void)
{
    static const uint8_t init_seq[] = {
        0xAE,       /* display off */
        0xD5, 0x80, /* clock divide / oscillator frequency */
        0xA8, (uint8_t)HEIGHT, /* multiplex ratio */
        0xD3, 0x00, /* display offset */
        0x20, 0x00, /* horizontal addressing mode */
        0x8D, 0x14, /* charge pump enable */
        0xA1,       /* segment remap */
        0xC8,       /* scan direction reversed */
        0xA6,       /* normal display */
        0x81, 0x80, /* contrast */
        0xD9, 0x21, /* precharge period */
        0xAF,       /* display on */
    };
    ESP_ERROR_CHECK(send_cmds(init_seq, sizeof(init_seq)));
}

void app_main(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_SSD1306_SDA_GPIO,
        .scl_io_num = CONFIG_SSD1306_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_SSD1306_I2C_ADDR,
        .scl_speed_hz = CONFIG_SSD1306_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config,
                                              &dev_handle));
    ESP_LOGI(TAG, "SSD1306 ready: addr 0x%02X, %dx%d, %d Hz",
             CONFIG_SSD1306_I2C_ADDR, WIDTH, HEIGHT,
             CONFIG_SSD1306_FREQUENCY_HZ);
    init_display();
    bool blink = false;
    while (1) {
        memset(fb, 0, sizeof(fb));
        for (int x = 0; x < WIDTH; x++) {
            set_pixel(x, 0, true);
            set_pixel(x, HEIGHT - 1, true);
        }
        for (int y = 0; y < HEIGHT; y++) {
            set_pixel(0, y, true);
            set_pixel(WIDTH - 1, y, true);
        }
        for (int i = 0; i < WIDTH; i++) {
            set_pixel(i, i * HEIGHT / WIDTH, true);
        }
        if (blink) {
            for (int x = 32; x < 48; x++) {
                for (int y = 24; y < 40; y++) {
                    set_pixel(x, y, true);
                }
            }
        }
        draw_framebuffer();
        ESP_LOGI(TAG, "Framebuffer refreshed, block=%s",
                 blink ? "on" : "off");
        blink = !blink;
        vTaskDelay(pdMS_TO_TICKS(CONFIG_SSD1306_REFRESH_INTERVAL_MS));
    }
}
