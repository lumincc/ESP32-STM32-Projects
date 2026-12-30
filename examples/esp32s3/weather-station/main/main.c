#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "weather_station";

#define DISPLAY_WIDTH CONFIG_WEATHER_DISPLAY_WIDTH
#define DISPLAY_HEIGHT CONFIG_WEATHER_DISPLAY_HEIGHT
#define DISPLAY_GAP_X CONFIG_WEATHER_DISPLAY_GAP_X
#define DISPLAY_GAP_Y CONFIG_WEATHER_DISPLAY_GAP_Y

#define I2C_TIMEOUT_MS 1000
#define POLL_TIMEOUT_MS 500
#define POLL_INTERVAL_MS 5

#define BME_REG_CHIP_ID 0xD0
#define BME_REG_CALIB1 0x88
#define BME_REG_CALIB2 0xE1
#define BME_REG_CTRL_HUM 0xF2
#define BME_REG_CTRL_MEAS 0xF4
#define BME_REG_CONFIG 0xF5
#define BME_REG_STATUS 0xF3
#define BME_REG_DATA 0xF7
#define BME_CHIP_ID_VALUE 0x60
#define BME_STATUS_MEASURING 0x08

#define COLOR_BLACK 0x0000
#define COLOR_WHITE 0xFFFF
#define COLOR_CYAN 0x07FF
#define COLOR_RED 0xF800

typedef struct {
    float temp_c;
    float humidity_pct;
    float pressure_hpa;
    bool valid;
    uint32_t seq;
} weather_sample_t;

typedef struct {
    int16_t dig_T1;
    int16_t dig_T2;
    int16_t dig_T3;
    uint16_t dig_P1;
    int16_t dig_P2;
    int16_t dig_P3;
    int16_t dig_P4;
    int16_t dig_P5;
    int16_t dig_P6;
    int16_t dig_P7;
    int16_t dig_P8;
    int16_t dig_P9;
    uint8_t dig_H1;
    int16_t dig_H2;
    uint8_t dig_H3;
    int16_t dig_H4;
    int16_t dig_H5;
    uint8_t dig_H6;
} bme280_calib_t;

static i2c_master_dev_handle_t bme_handle;
static spi_device_handle_t display_handle;
static bme280_calib_t calib;

static esp_err_t bme_reg_write(uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = {reg, value};
    return i2c_master_transmit(bme_handle, buf, sizeof(buf),
                               I2C_TIMEOUT_MS / portTICK_PERIOD_MS);
}

static esp_err_t bme_reg_read(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(bme_handle, &reg, 1, data, len,
                                       I2C_TIMEOUT_MS / portTICK_PERIOD_MS);
}

static int16_t read_le16s(const uint8_t *data, size_t offset)
{
    return (int16_t)((uint16_t)data[offset] |
                     ((uint16_t)data[offset + 1] << 8));
}

static uint16_t read_le16u(const uint8_t *data, size_t offset)
{
    return (uint16_t)data[offset] |
           ((uint16_t)data[offset + 1] << 8);
}

static void parse_calib(const uint8_t *raw1, const uint8_t *raw2)
{
    calib.dig_T1 = read_le16s(raw1, 0);
    calib.dig_T2 = read_le16s(raw1, 2);
    calib.dig_T3 = read_le16s(raw1, 4);
    calib.dig_P1 = read_le16u(raw1, 6);
    calib.dig_P2 = read_le16s(raw1, 8);
    calib.dig_P3 = read_le16s(raw1, 10);
    calib.dig_P4 = read_le16s(raw1, 12);
    calib.dig_P5 = read_le16s(raw1, 14);
    calib.dig_P6 = read_le16s(raw1, 16);
    calib.dig_P7 = read_le16s(raw1, 18);
    calib.dig_P8 = read_le16s(raw1, 20);
    calib.dig_P9 = read_le16s(raw1, 22);
    calib.dig_H1 = raw1[24];
    calib.dig_H2 = read_le16s(raw2, 0);
    calib.dig_H3 = raw2[2];
    calib.dig_H4 = (int16_t)((raw2[3] << 4) | (raw2[4] & 0x0F));
    calib.dig_H5 = (int16_t)((raw2[5] << 4) | (raw2[4] >> 4));
    calib.dig_H6 = raw2[6];
}

static float compensate_temperature(int32_t adc_t, float *t_fine_out)
{
    float var1 = ((adc_t / 16384.0f) - (calib.dig_T1 / 1024.0f)) *
                 calib.dig_T2;
    float diff = adc_t / 131072.0f - calib.dig_T1 / 8192.0f;
    float var2 = diff * diff * calib.dig_T3;
    *t_fine_out = var1 + var2;
    return *t_fine_out / 5120.0f;
}

static float compensate_pressure(int32_t adc_p, float t_fine)
{
    float var1 = t_fine / 2.0f - 64000.0f;
    float var2 = var1 * var1 * calib.dig_P6 / 32768.0f +
                 var1 * calib.dig_P5 * 2.0f;
    var2 = var2 / 4.0f + calib.dig_P4 * 65536.0f;
    var1 = (calib.dig_P3 * var1 * var1 / 524288.0f +
            calib.dig_P2 * var1) / 524288.0f;
    var1 = (1.0f + var1 / 32768.0f) * calib.dig_P1;
    float p = 1048576.0f - (float)adc_p;
    p = (p - var2 / 4096.0f) * 65536.0f / var1;
    var1 = calib.dig_P9 * p * p / 2147483648.0f +
           p * calib.dig_P8 / 32768.0f;
    var2 = p * p / 32768.0f * calib.dig_P7 / 32768.0f;
    return (p + (var1 + var2) / 16.0f) / 100.0f;
}

static float compensate_humidity(int32_t adc_h, float t_fine)
{
    float var1 = t_fine - 76800.0f;
    float var2 = adc_h - (calib.dig_H4 * 64.0f +
                          calib.dig_H5 / 16384.0f * var1);
    float factor = 1.0f + calib.dig_H3 / 67108864.0f * var1 *
                            (1.0f + calib.dig_H3 / 67108864.0f * var1);
    var2 = var2 * (calib.dig_H2 / 65536.0f * factor);
    float h = var2 * (1.0f + calib.dig_H6 / 67108864.0f * var1 *
                              (1.0f + calib.dig_H6 / 67108864.0f * var1));
    h = h * 100.0f / 1024.0f;
    if (h < 0.0f) {
        h = 0.0f;
    } else if (h > 100.0f) {
        h = 100.0f;
    }
    return h;
}

static esp_err_t bme280_init(void)
{
    uint8_t chip_id = 0;
    esp_err_t err = bme_reg_read(BME_REG_CHIP_ID, &chip_id, 1);
    if (err != ESP_OK) {
        return err;
    }
    if (chip_id != BME_CHIP_ID_VALUE) {
        ESP_LOGE(TAG, "Unexpected BME280 chip id 0x%02X", chip_id);
        return ESP_ERR_INVALID_RESPONSE;
    }
    uint8_t raw1[25];
    uint8_t raw2[7];
    err = bme_reg_read(BME_REG_CALIB1, raw1, sizeof(raw1));
    if (err != ESP_OK) {
        return err;
    }
    err = bme_reg_read(BME_REG_CALIB2, raw2, sizeof(raw2));
    if (err != ESP_OK) {
        return err;
    }
    parse_calib(raw1, raw2);
    err = bme_reg_write(BME_REG_CTRL_HUM, 0x01);
    if (err != ESP_OK) {
        return err;
    }
    return bme_reg_write(BME_REG_CONFIG, 0xA0);
}

static esp_err_t bme280_read_sample(uint32_t seq, weather_sample_t *sample)
{
    memset(sample, 0, sizeof(*sample));
    sample->seq = seq;
    esp_err_t err = bme_reg_write(BME_REG_CTRL_MEAS, 0x25);
    if (err != ESP_OK) {
        return err;
    }
    uint32_t waited_ms = 0;
    while (1) {
        uint8_t status = 0;
        err = bme_reg_read(BME_REG_STATUS, &status, 1);
        if (err != ESP_OK) {
            return err;
        }
        if ((status & BME_STATUS_MEASURING) == 0) {
            break;
        }
        if (waited_ms >= POLL_TIMEOUT_MS) {
            return ESP_ERR_TIMEOUT;
        }
        vTaskDelay(pdMS_TO_TICKS(POLL_INTERVAL_MS));
        waited_ms += POLL_INTERVAL_MS;
    }
    uint8_t data[8];
    err = bme_reg_read(BME_REG_DATA, data, sizeof(data));
    if (err != ESP_OK) {
        return err;
    }
    int32_t adc_p = ((int32_t)data[0] << 12) | ((int32_t)data[1] << 4) |
                    (data[2] >> 4);
    int32_t adc_t = ((int32_t)data[3] << 12) | ((int32_t)data[4] << 4) |
                    (data[5] >> 4);
    int32_t adc_h = ((int32_t)data[6] << 8) | data[7];
    float t_fine = 0.0f;
    sample->temp_c = compensate_temperature(adc_t, &t_fine);
    sample->pressure_hpa = compensate_pressure(adc_p, t_fine);
    sample->humidity_pct = compensate_humidity(adc_h, t_fine);
    sample->valid = true;
    return ESP_OK;
}

static void display_send_cmd(uint8_t cmd)
{
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_WEATHER_DISPLAY_DC_GPIO, 0));
    spi_transaction_t trans = {
        .length = 8,
        .tx_buffer = &cmd,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(display_handle, &trans));
}

static void display_send_data(const uint8_t *data, size_t len)
{
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_WEATHER_DISPLAY_DC_GPIO, 1));
    spi_transaction_t trans = {
        .length = len * 8,
        .tx_buffer = data,
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(display_handle, &trans));
}

static void display_send_cmd_data(uint8_t cmd, const uint8_t *data, size_t len)
{
    display_send_cmd(cmd);
    display_send_data(data, len);
}

static void display_set_window(uint16_t x0, uint16_t y0, uint16_t x1,
                               uint16_t y1)
{
    uint8_t d[4];
    d[0] = (uint8_t)((x0 + DISPLAY_GAP_X) >> 8);
    d[1] = (uint8_t)(x0 + DISPLAY_GAP_X);
    d[2] = (uint8_t)((x1 + DISPLAY_GAP_X) >> 8);
    d[3] = (uint8_t)(x1 + DISPLAY_GAP_X);
    display_send_cmd_data(0x2A, d, 4);
    d[0] = (uint8_t)((y0 + DISPLAY_GAP_Y) >> 8);
    d[1] = (uint8_t)(y0 + DISPLAY_GAP_Y);
    d[2] = (uint8_t)((y1 + DISPLAY_GAP_Y) >> 8);
    d[3] = (uint8_t)(y1 + DISPLAY_GAP_Y);
    display_send_cmd_data(0x2B, d, 4);
}

static void display_init(void)
{
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_WEATHER_DISPLAY_RST_GPIO, 0));
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_WEATHER_DISPLAY_RST_GPIO, 1));
    vTaskDelay(pdMS_TO_TICKS(10));
    display_send_cmd(0x11);
    vTaskDelay(pdMS_TO_TICKS(120));
    uint8_t madctl[1] = {0x00};
    display_send_cmd_data(0x36, madctl, 1);
    uint8_t pixel_format[1] = {0x05};
    display_send_cmd_data(0x3A, pixel_format, 1);
    uint8_t col[4] = {(uint8_t)(DISPLAY_GAP_X >> 8),
                      (uint8_t)DISPLAY_GAP_X,
                      (uint8_t)((DISPLAY_GAP_X + DISPLAY_WIDTH - 1) >> 8),
                      (uint8_t)(DISPLAY_GAP_X + DISPLAY_WIDTH - 1)};
    display_send_cmd_data(0x2A, col, 4);
    uint8_t row[4] = {(uint8_t)(DISPLAY_GAP_Y >> 8),
                      (uint8_t)DISPLAY_GAP_Y,
                      (uint8_t)((DISPLAY_GAP_Y + DISPLAY_HEIGHT - 1) >> 8),
                      (uint8_t)(DISPLAY_GAP_Y + DISPLAY_HEIGHT - 1)};
    display_send_cmd_data(0x2B, row, 4);
    uint8_t vrh[2] = {0x19, 0x1A};
    display_send_cmd_data(0xC0, vrh, 2);
    uint8_t vsh[1] = {0x01};
    display_send_cmd_data(0xC1, vsh, 1);
    uint8_t vsn[1] = {0x10};
    display_send_cmd_data(0xC2, vsn, 1);
    uint8_t bt1[1] = {0x12};
    display_send_cmd_data(0xC3, bt1, 1);
    uint8_t bt2[1] = {0x2A};
    display_send_cmd_data(0xC4, bt2, 1);
    uint8_t contrast[1] = {0x2A};
    display_send_cmd_data(0xC5, contrast, 1);
    uint8_t gamma_adj[1] = {0x85};
    display_send_cmd_data(0xC7, gamma_adj, 1);
    uint8_t frame1[2] = {0x00, 0x1E};
    display_send_cmd_data(0xB1, frame1, 2);
    uint8_t frame2[2] = {0x00, 0x1E};
    display_send_cmd_data(0xB2, frame2, 2);
    uint8_t frame3[4] = {0x00, 0x1E, 0x00, 0x1E};
    display_send_cmd_data(0xB3, frame3, 4);
    uint8_t inv_display[1] = {0x07};
    display_send_cmd_data(0xB4, inv_display, 1);
    display_send_cmd(0x21);
    display_send_cmd(0x29);
}

static void display_fill_rect(uint16_t x0, uint16_t y0, uint16_t width,
                              uint16_t height, uint16_t color)
{
    static uint8_t line_buf[256 * 2];
    for (uint16_t i = 0; i < width; i++) {
        line_buf[2 * i] = (uint8_t)(color >> 8);
        line_buf[2 * i + 1] = (uint8_t)color;
    }
    for (uint16_t y = 0; y < height; y++) {
        display_set_window(x0, y0 + y, x0 + width - 1, y0 + y);
        display_send_cmd(0x2C);
        display_send_data(line_buf, width * 2);
    }
}

static void display_pixel(uint16_t x, uint16_t y, uint16_t color)
{
    display_set_window(x, y, x, y);
    display_send_cmd(0x2C);
    uint8_t px[2] = {(uint8_t)(color >> 8), (uint8_t)color};
    display_send_data(px, sizeof(px));
}

typedef struct {
    char ch;
    uint8_t bits[5];
} glyph_t;

static const glyph_t FONT[] = {
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00}},
    {'!', {0x00, 0x00, 0x5F, 0x00, 0x00}},
    {'0', {0x3E, 0x41, 0x45, 0x47, 0x3E}},
    {'1', {0x04, 0x42, 0x7F, 0x40, 0x00}},
    {'2', {0x42, 0x41, 0x41, 0x49, 0x42}},
    {'3', {0x49, 0x41, 0x49, 0x49, 0x7F}},
    {'4', {0x18, 0x14, 0x12, 0x7F, 0x10}},
    {'5', {0x65, 0x45, 0x45, 0x45, 0x7D}},
    {'6', {0x3E, 0x41, 0x49, 0x49, 0x7D}},
    {'7', {0x01, 0x01, 0x7D, 0x5D, 0x61}},
    {'8', {0x3E, 0x49, 0x49, 0x49, 0x3E}},
    {'9', {0x3E, 0x41, 0x41, 0x49, 0x7F}},
    {'A', {0x7E, 0x09, 0x09, 0x09, 0x7E}},
    {'B', {0x7F, 0x49, 0x49, 0x36, 0x36}},
    {'C', {0x3E, 0x41, 0x41, 0x41, 0x41}},
    {'D', {0x7F, 0x41, 0x41, 0x41, 0x3E}},
    {'E', {0x7F, 0x49, 0x49, 0x49, 0x49}},
    {'F', {0x7F, 0x09, 0x09, 0x09, 0x09}},
    {'G', {0x3E, 0x41, 0x41, 0x49, 0x7D}},
    {'H', {0x7F, 0x08, 0x08, 0x08, 0x7F}},
    {'I', {0x41, 0x41, 0x7F, 0x41, 0x41}},
    {'J', {0x20, 0x40, 0x41, 0x3F, 0x3F}},
    {'K', {0x7F, 0x08, 0x14, 0x22, 0x41}},
    {'L', {0x7F, 0x40, 0x40, 0x40, 0x40}},
    {'M', {0x7F, 0x0A, 0x0C, 0x0A, 0x7F}},
    {'N', {0x7F, 0x1E, 0x3C, 0x20, 0x7F}},
    {'O', {0x3E, 0x41, 0x41, 0x41, 0x3E}},
    {'P', {0x7F, 0x09, 0x09, 0x09, 0x06}},
    {'Q', {0x3E, 0x41, 0x51, 0x61, 0x1E}},
    {'R', {0x7F, 0x09, 0x19, 0x22, 0x62}},
    {'S', {0x42, 0x41, 0x49, 0x49, 0x71}},
    {'T', {0x01, 0x01, 0x7F, 0x01, 0x01}},
    {'U', {0x3F, 0x40, 0x40, 0x40, 0x3F}},
    {'V', {0x1F, 0x3F, 0x40, 0x3F, 0x1F}},
    {'W', {0x7F, 0x28, 0x18, 0x28, 0x7F}},
    {'X', {0x41, 0x22, 0x1C, 0x22, 0x41}},
    {'Y', {0x03, 0x03, 0x7C, 0x03, 0x03}},
    {'Z', {0x41, 0x41, 0x49, 0x45, 0x43}},
    {'a', {0x2C, 0x62, 0x62, 0x62, 0x3C}},
    {'h', {0x7F, 0x04, 0x04, 0x7C, 0x78}},
    {'-', {0x08, 0x08, 0x08, 0x08, 0x08}},
    {'.', {0x00, 0x60, 0x60, 0x00, 0x00}},
    {'%', {0x11, 0x0A, 0x04, 0x0A, 0x11}},
};

static const uint8_t *glyph_bits(char ch)
{
    for (size_t i = 0; i < sizeof(FONT) / sizeof(FONT[0]); i++) {
        if (FONT[i].ch == ch) {
            return FONT[i].bits;
        }
    }
    return FONT[0].bits;
}

static void display_char(uint16_t x, uint16_t y, uint8_t scale,
                         uint16_t color, char ch)
{
    const uint8_t *bits = glyph_bits(ch);
    for (uint16_t col = 0; col < 5; col++) {
        for (uint16_t row = 0; row < 7; row++) {
            if ((bits[col] >> row) & 1) {
                for (uint8_t dy = 0; dy < scale; dy++) {
                    for (uint8_t dx = 0; dx < scale; dx++) {
                        display_pixel(x + col * scale + dx,
                                      y + row * scale + dy, color);
                    }
                }
            }
        }
    }
}

static void display_string(uint16_t x, uint16_t y, uint8_t scale,
                           uint16_t color, const char *text)
{
    uint16_t cx = x;
    for (const char *p = text; *p != '\0'; p++) {
        display_char(cx, y, scale, color, *p);
        cx += 6 * scale;
    }
}

static void draw_row(uint16_t y, const char *label, const char *value,
                     uint16_t value_color)
{
    display_string(10, y, 2, COLOR_WHITE, label);
    display_string(10, y + 16, 2, value_color, value);
}

static void draw_screen(const weather_sample_t *sample)
{
    display_fill_rect(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT, COLOR_BLACK);
    display_string(22, 8, 2, COLOR_WHITE, "WEATHER");
    display_fill_rect(0, 28, DISPLAY_WIDTH, 2, COLOR_WHITE);
    char buf[16];
    if (sample->valid) {
        snprintf(buf, sizeof(buf), "%.1f C", sample->temp_c);
        draw_row(38, "TEMP", buf, COLOR_CYAN);
        snprintf(buf, sizeof(buf), "%.1f %%", sample->humidity_pct);
        draw_row(78, "HUM", buf, COLOR_CYAN);
        snprintf(buf, sizeof(buf), "%.1f hPa", sample->pressure_hpa);
        draw_row(118, "PRES", buf, COLOR_CYAN);
    } else {
        draw_row(38, "TEMP", "ERR", COLOR_RED);
        draw_row(78, "HUM", "ERR", COLOR_RED);
        draw_row(118, "PRES", "ERR", COLOR_RED);
    }
}

void app_main(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = (i2c_port_t)CONFIG_WEATHER_I2C_PORT,
        .sda_io_num = CONFIG_WEATHER_I2C_SDA_GPIO,
        .scl_io_num = CONFIG_WEATHER_I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_WEATHER_BME280_ADDR,
        .scl_speed_hz = CONFIG_WEATHER_I2C_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config,
                                              &bme_handle));
    ESP_ERROR_CHECK(bme280_init());
    ESP_LOGI(TAG, "BME280 ready at addr 0x%02X", CONFIG_WEATHER_BME280_ADDR);

    spi_bus_config_t bus_cfg = {
        .mosi_io_num = CONFIG_WEATHER_SPI_MOSI_GPIO,
        .miso_io_num = CONFIG_WEATHER_SPI_MISO_GPIO,
        .sclk_io_num = CONFIG_WEATHER_SPI_SCLK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = DISPLAY_WIDTH * 2,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_cfg,
                                       SPI_DMA_CH_AUTO));
    spi_device_interface_config_t dev_cfg = {
        .mode = 0,
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = CONFIG_WEATHER_SPI_CLOCK_HZ,
        .spics_io_num = CONFIG_WEATHER_DISPLAY_CS_GPIO,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_cfg, &display_handle));

    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_WEATHER_DISPLAY_DC_GPIO,
                                       GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_WEATHER_DISPLAY_RST_GPIO,
                                       GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_WEATHER_DISPLAY_BL_GPIO,
                                       GPIO_MODE_OUTPUT));
    display_init();
    ESP_ERROR_CHECK(gpio_set_level(CONFIG_WEATHER_DISPLAY_BL_GPIO, 1));

    uint32_t seq = 0;
    while (1) {
        weather_sample_t sample = {0};
        esp_err_t err = bme280_read_sample(seq, &sample);
        if (err == ESP_OK) {
            ESP_LOGI(TAG,
                     "seq=%lu temp=%.2f C humidity=%.2f %% "
                     "pressure=%.2f hPa valid=%d",
                     (unsigned long)sample.seq, sample.temp_c,
                     sample.humidity_pct, sample.pressure_hpa,
                     sample.valid ? 1 : 0);
        } else {
            ESP_LOGW(TAG, "seq=%lu read failed: %s", (unsigned long)seq,
                     esp_err_to_name(err));
        }
        draw_screen(&sample);
        seq++;
        vTaskDelay(pdMS_TO_TICKS(CONFIG_WEATHER_SAMPLE_INTERVAL_MS));
    }
}
