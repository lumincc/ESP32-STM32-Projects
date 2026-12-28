#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "rgbmeter";

#define TIMEOUT_MS 1000
#define OLED_WIDTH 128
#define OLED_HEIGHT 64
#define OLED_PAGES (OLED_HEIGHT / 8)
#define REG_ALS_CONFIG 0x00
#define REG_IT 0x01
#define REG_POWER_SAVE 0x03
#define REG_WHITE_LSB 0x04
#define REG_RED_LSB 0x06
#define REG_GREEN_LSB 0x08
#define REG_BLUE_LSB 0x0A

static i2c_master_dev_handle_t veml_handle;
static i2c_master_dev_handle_t oled_handle;
static uint8_t oled_fb[OLED_WIDTH * OLED_PAGES];

static esp_err_t reg_write(i2c_master_dev_handle_t handle, uint8_t reg,
                           uint8_t value)
{
    uint8_t buf[2] = {reg, value};
    return i2c_master_transmit(handle, buf, sizeof(buf),
                               TIMEOUT_MS / portTICK_PERIOD_MS);
}

static esp_err_t reg_read16(i2c_master_dev_handle_t handle, uint8_t reg,
                            uint16_t *value)
{
    uint8_t data[2] = {0, 0};
    esp_err_t ret = i2c_master_transmit_receive(handle, &reg, 1, data,
                                                sizeof(data),
                                                TIMEOUT_MS /
                                                    portTICK_PERIOD_MS);
    if (ret != ESP_OK) {
        return ret;
    }
    *value = (uint16_t)data[0] | ((uint16_t)data[1] << 8);
    return ESP_OK;
}

static void veml_init(void)
{
    ESP_ERROR_CHECK(reg_write(veml_handle, REG_ALS_CONFIG, 0x01));
    ESP_ERROR_CHECK(reg_write(veml_handle, REG_IT,
                              (uint8_t)CONFIG_RGBMETER_IT));
    ESP_ERROR_CHECK(reg_write(veml_handle, REG_POWER_SAVE, 0x00));
    int wait_ms = (CONFIG_RGBMETER_IT + 1) * 40 + 10;
    vTaskDelay(pdMS_TO_TICKS(wait_ms));
    ESP_LOGI(TAG, "VEML6040 ready: addr 0x%02X, IT %d (%d ms)",
             CONFIG_RGBMETER_VEML6040_ADDR, CONFIG_RGBMETER_IT, wait_ms);
}

static esp_err_t veml_read(uint16_t *w, uint16_t *r, uint16_t *g,
                           uint16_t *b)
{
    esp_err_t ret = reg_read16(veml_handle, REG_WHITE_LSB, w);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = reg_read16(veml_handle, REG_RED_LSB, r);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = reg_read16(veml_handle, REG_GREEN_LSB, g);
    if (ret != ESP_OK) {
        return ret;
    }
    return reg_read16(veml_handle, REG_BLUE_LSB, b);
}

static esp_err_t oled_send_cmds(const uint8_t *cmds, size_t n)
{
    uint8_t buf[64];
    if (n + 1 > sizeof(buf)) {
        return ESP_ERR_INVALID_ARG;
    }
    buf[0] = 0x00;
    memcpy(buf + 1, cmds, n);
    return i2c_master_transmit(oled_handle, buf, n + 1,
                               TIMEOUT_MS / portTICK_PERIOD_MS);
}

static void oled_set_pixel(int x, int y, bool on)
{
    if (x < 0 || x >= OLED_WIDTH || y < 0 || y >= OLED_HEIGHT) {
        return;
    }
    uint8_t *byte = &oled_fb[(y >> 3) * OLED_WIDTH + x];
    if (on) {
        *byte |= (uint8_t)(1u << (y & 7));
    } else {
        *byte &= (uint8_t)~(1u << (y & 7));
    }
}

static void oled_draw(void)
{
    for (int page = 0; page < OLED_PAGES; page++) {
        uint8_t cmds[6] = {0x21, 0x00, (uint8_t)(OLED_WIDTH - 1),
                           0x22, (uint8_t)page, (uint8_t)(page + 1)};
        (void)oled_send_cmds(cmds, sizeof(cmds));
        uint8_t buf[OLED_WIDTH + 1];
        buf[0] = 0x40;
        memcpy(buf + 1, &oled_fb[page * OLED_WIDTH], OLED_WIDTH);
        ESP_ERROR_CHECK(i2c_master_transmit(oled_handle, buf, sizeof(buf),
                                            TIMEOUT_MS / portTICK_PERIOD_MS));
    }
}

static void oled_init(void)
{
    static const uint8_t init_seq[] = {
        0xAE, 0xD5, 0x80, 0xA8, (uint8_t)OLED_HEIGHT, 0xD3, 0x00,
        0x20, 0x00, 0x8D, 0x14, 0xA1, 0xC8, 0xA6, 0x81, 0x80,
        0xD9, 0x21, 0xAF,
    };
    ESP_ERROR_CHECK(oled_send_cmds(init_seq, sizeof(init_seq)));
}

static void oled_draw_bars(uint16_t w, uint16_t r, uint16_t g,
                           uint16_t b)
{
    memset(oled_fb, 0, sizeof(oled_fb));
    uint16_t values[4] = {w, r, g, b};
    uint16_t maxv = 1;
    for (int i = 0; i < 4; i++) {
        if (values[i] > maxv) {
            maxv = values[i];
        }
    }
    for (int row = 0; row < 4; row++) {
        int y0 = 4 + row * 14;
        for (int x = 0; x < OLED_WIDTH; x++) {
            oled_set_pixel(x, y0, true);
        }
        int len = (int)((uint32_t)values[row] * 120 / maxv);
        for (int x = 4; x < 4 + len; x++) {
            for (int y = y0 + 1; y < y0 + 8; y++) {
                oled_set_pixel(x, y, true);
            }
        }
        for (int y = y0; y < y0 + 9; y++) {
            oled_set_pixel(2, y, true);
        }
    }
    oled_draw();
}

static int pct_diff(uint16_t value, int ref)
{
    if (ref == 0) {
        return 0;
    }
    int diff = (int)value - ref;
    if (diff < 0) {
        diff = -diff;
    }
    return diff * 100 / ref;
}

void app_main(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_RGBMETER_SDA_GPIO,
        .scl_io_num = CONFIG_RGBMETER_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t veml_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_RGBMETER_VEML6040_ADDR,
        .scl_speed_hz = CONFIG_RGBMETER_I2C_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &veml_config,
                                              &veml_handle));

    i2c_device_config_t oled_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_RGBMETER_SSD1306_ADDR,
        .scl_speed_hz = CONFIG_RGBMETER_I2C_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &oled_config,
                                              &oled_handle));

    veml_init();
    oled_init();
    ESP_LOGI(TAG, "RGBmeter ready: SDA GPIO %d, SCL GPIO %d, %d Hz",
             CONFIG_RGBMETER_SDA_GPIO, CONFIG_RGBMETER_SCL_GPIO,
             CONFIG_RGBMETER_I2C_FREQUENCY_HZ);

    while (1) {
        uint16_t w = 0, r = 0, g = 0, b = 0;
        if (veml_read(&w, &r, &g, &b) == ESP_OK) {
            int dw = pct_diff(w, CONFIG_RGBMETER_REF_W);
            int dr = pct_diff(r, CONFIG_RGBMETER_REF_R);
            int dg = pct_diff(g, CONFIG_RGBMETER_REF_G);
            int db = pct_diff(b, CONFIG_RGBMETER_REF_B);
            ESP_LOGI(TAG, "RGBW W=%u R=%u G=%u B=%u | ref "
                     "W=%d R=%d G=%d B=%d | diff %% W=%d R=%d "
                     "G=%d B=%d",
                     w, r, g, b, CONFIG_RGBMETER_REF_W,
                     CONFIG_RGBMETER_REF_R, CONFIG_RGBMETER_REF_G,
                     CONFIG_RGBMETER_REF_B, dw, dr, dg, db);
            oled_draw_bars(w, r, g, b);
        } else {
            ESP_LOGW(TAG, "VEML6040 read failed");
        }
        vTaskDelay(pdMS_TO_TICKS(
                       CONFIG_RGBMETER_SAMPLE_INTERVAL_MS));
    }
}
