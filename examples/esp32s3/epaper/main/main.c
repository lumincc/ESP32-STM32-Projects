#include <stdint.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "epaper";

#define WIDTH CONFIG_EPAPER_WIDTH
#define HEIGHT CONFIG_EPAPER_HEIGHT
#define ROW_BYTES ((WIDTH + 7) / 8)
#define FRAME_BYTES (ROW_BYTES * HEIGHT)

static spi_device_handle_t dev_handle;

static void send_cmd(uint8_t cmd)
{
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_EPAPER_DC_GPIO, 0));
    spi_transaction_t trans = {
        .length = 8,
        .tx_buffer = &cmd,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(dev_handle, &trans));
}

static void send_data(const uint8_t *data, size_t len)
{
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_EPAPER_DC_GPIO, 1));
    spi_transaction_t trans = {
        .length = len * 8,
        .tx_buffer = data,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(dev_handle, &trans));
}

static bool wait_busy(int level, int timeout_ms)
{
    int elapsed = 0;
    while (gpio_get_level(CONFIG_EPAPER_BUSY_GPIO) != level &&
           elapsed < timeout_ms) {
        vTaskDelay(pdMS_TO_TICKS(10));
        elapsed += 10;
    }
    return gpio_get_level(CONFIG_EPAPER_BUSY_GPIO) == level;
}

static void epaper_reset(void)
{
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_EPAPER_RST_GPIO,
                                       GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_EPAPER_BUSY_GPIO,
                                       GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_EPAPER_RST_GPIO, 0));
    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_EPAPER_RST_GPIO, 1));
    vTaskDelay(pdMS_TO_TICKS(100));
    if (!wait_busy(1, 2000)) {
        ESP_LOGW(TAG, "BUSY did not go high after reset");
    }
}

static void epaper_init(void)
{
    epaper_reset();
    send_cmd(0x28);
    send_cmd(0x2F);
}

static void build_frames(uint8_t *black, uint8_t *red)
{
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            bool on_black = ((x / 16) + (y / 16)) % 2 == 0;
            bool on_red = (x % 32) < 8;
            uint8_t *b = &black[(y * ROW_BYTES) + (x / 8)];
            uint8_t *r = &red[(y * ROW_BYTES) + (x / 8)];
            if (on_black) {
                *b |= (uint8_t)(1u << (x & 7));
            }
            if (on_red) {
                *r |= (uint8_t)(1u << (x & 7));
            }
        }
    }
}

static void epaper_refresh(void)
{
    static uint8_t black[FRAME_BYTES];
    static uint8_t red[FRAME_BYTES];
    build_frames(black, red);
    send_cmd(0x24);
    send_data(black, sizeof(black));
    send_cmd(0x26);
    send_data(red, sizeof(red));
    send_cmd(0x22);
    uint8_t refresh = 0xFF;
    send_data(&refresh, 1);
    if (wait_busy(1, 5000)) {
        ESP_LOGI(TAG, "EPAPER refresh done, BUSY high");
    } else {
        ESP_LOGW(TAG, "EPAPER refresh timeout, BUSY=%d",
                 gpio_get_level(CONFIG_EPAPER_BUSY_GPIO));
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_EPAPER_DC_GPIO,
                                       GPIO_MODE_OUTPUT));

    spi_bus_config_t bus_config = {
        .miso_io_num = -1,
        .mosi_io_num = CONFIG_EPAPER_MOSI_GPIO,
        .sclk_io_num = CONFIG_EPAPER_SCLK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = FRAME_BYTES,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_config,
                                       SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev_config = {
        .mode = 0,
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = CONFIG_EPAPER_SPI_CLOCK_HZ,
        .spics_io_num = CONFIG_EPAPER_CS_GPIO,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_config,
                                       &dev_handle));

    ESP_LOGI(TAG, "EPAPER SSD1680 %dx%d: DC GPIO %d, RST GPIO %d, "
             "CS GPIO %d, MOSI GPIO %d, SCLK GPIO %d, BUSY GPIO %d, "
             "%d Hz, %d bytes/plane",
             WIDTH, HEIGHT, CONFIG_EPAPER_DC_GPIO,
             CONFIG_EPAPER_RST_GPIO, CONFIG_EPAPER_CS_GPIO,
             CONFIG_EPAPER_MOSI_GPIO, CONFIG_EPAPER_SCLK_GPIO,
             CONFIG_EPAPER_BUSY_GPIO, CONFIG_EPAPER_SPI_CLOCK_HZ,
             FRAME_BYTES);

    epaper_init();
    while (1) {
        epaper_refresh();
        vTaskDelay(pdMS_TO_TICKS(CONFIG_EPAPER_REFRESH_MS));
    }
}
