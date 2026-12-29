#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "motor_monitor";

#define REG_DEVID 0x00
#define REG_DATA_FORMAT 0x1E
#define REG_BW_RATE 0x1F
#define REG_POWER_CTL 0x20
#define REG_DATAX 0x32

#define DEVID_EXPECTED 0xE5
#define SAMPLE_RATE_HZ 400
#define SAMPLE_PERIOD_US 2500
#define BW_RATE_400HZ 0x0C
#define FFT_MAX 1024

typedef struct {
    int16_t x;
    int16_t y;
    int16_t z;
    float x_g;
    float y_g;
    float z_g;
} vibration_sample_t;

typedef struct {
    float rpm;
    float one_x_g;
    float baseline_g;
    float ratio;
    bool imbalance;
    uint32_t window_start_us;
} health_report_t;

static const float range_g_by_code[4] = {2.0f, 4.0f, 8.0f, 16.0f};

static spi_device_handle_t dev_handle;
static uint32_t fft_size = CONFIG_MOTOR_FFT_SIZE;
static volatile uint32_t tach_pulse_count;
static SemaphoreHandle_t tach_mutex;
static SemaphoreHandle_t rpm_mutex;
static float current_rpm;

static bool is_power_of_two(uint32_t n)
{
    return n != 0 && (n & (n - 1)) == 0;
}

static esp_err_t spi_read_reg(uint8_t reg, uint8_t *buf, size_t len)
{
    if (len == 0 || len > 7) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t tx[8] = {0};
    uint8_t rx[8] = {0};
    tx[0] = (uint8_t)(0x80U | reg);
    spi_transaction_t trans = {
        .length = (int)(len + 1) * 8,
        .rxlength = (int)(len + 1) * 8,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    esp_err_t ret = spi_device_polling_transmit(dev_handle, &trans);
    if (ret == ESP_OK) {
        memcpy(buf, &rx[1], len);
    }
    return ret;
}

static esp_err_t spi_write_reg(uint8_t reg, uint8_t value)
{
    uint8_t tx[2] = {reg, value};
    spi_transaction_t trans = {
        .length = 16,
        .tx_buffer = tx,
    };
    return spi_device_polling_transmit(dev_handle, &trans);
}

static int16_t decode_axis(uint8_t low, uint8_t high)
{
    return (int16_t)(((uint16_t)high << 8) | low) >> 6;
}

static esp_err_t adxl_read_sample(vibration_sample_t *out)
{
    uint8_t buf[6];
    esp_err_t ret = spi_read_reg(REG_DATAX, buf, sizeof(buf));
    if (ret != ESP_OK) {
        return ret;
    }
    out->x = decode_axis(buf[0], buf[1]);
    out->y = decode_axis(buf[2], buf[3]);
    out->z = decode_axis(buf[4], buf[5]);
    float scale = range_g_by_code[CONFIG_MOTOR_ADXL_RANGE] / 512.0f;
    out->x_g = (float)out->x * scale;
    out->y_g = (float)out->y * scale;
    out->z_g = (float)out->z * scale;
    return ESP_OK;
}

static void fft_forward(float *re, float *im, uint32_t n)
{
    for (uint32_t i = 1, j = 0; i < n; i++) {
        uint32_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            float t;
            t = re[i];
            re[i] = re[j];
            re[j] = t;
            t = im[i];
            im[i] = im[j];
            im[j] = t;
        }
    }
    for (uint32_t len = 2; len <= n; len <<= 1) {
        double angle = -2.0 * M_PI / (double)len;
        float wr_step = (float)cos(angle);
        float wi_step = (float)sin(angle);
        uint32_t half = len / 2;
        for (uint32_t base = 0; base < n; base += len) {
            float wr = 1.0f;
            float wi = 0.0f;
            for (uint32_t k = 0; k < half; k++) {
                uint32_t a = base + k;
                uint32_t b = a + half;
                float br = re[b] * wr - im[b] * wi;
                float bi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - br;
                im[b] = im[a] - bi;
                re[a] += br;
                im[a] += bi;
                float next_wr = wr * wr_step - wi * wi_step;
                wi = wr * wi_step + wi * wr_step;
                wr = next_wr;
            }
        }
    }
}

static float axis_amplitude_at_bin(const float *values, uint32_t n, uint32_t bin,
                                   float *re, float *im)
{
    float mean = 0.0f;
    for (uint32_t i = 0; i < n; i++) {
        mean += values[i];
    }
    mean /= (float)n;
    for (uint32_t i = 0; i < n; i++) {
        float hann = 0.5f * (1.0f - (float)cos(2.0 * M_PI * (double)i /
                                               (double)(n - 1)));
        re[i] = (values[i] - mean) * hann;
        im[i] = 0.0f;
    }
    fft_forward(re, im, n);
    float mag = sqrtf(re[bin] * re[bin] + im[bin] * im[bin]);
    return (4.0f / (float)n) * mag;
}

static void wait_until_us(int64_t deadline_us)
{
    while (esp_timer_get_time() < deadline_us) {
    }
}

static void IRAM_ATTR tach_isr_handler(void *arg)
{
    (void)arg;
    tach_pulse_count++;
}

static void tach_task(void *param)
{
    (void)param;
    int64_t last_us = esp_timer_get_time();
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        int64_t now_us = esp_timer_get_time();
        float window_seconds = (float)(now_us - last_us) / 1000000.0f;
        last_us = now_us;
        uint32_t pulses = 0;
        xSemaphoreTake(tach_mutex, portMAX_DELAY);
        pulses = tach_pulse_count;
        tach_pulse_count = 0;
        xSemaphoreGive(tach_mutex);
        float rpm = (float)pulses * 60.0f /
                    (window_seconds * (float)CONFIG_MOTOR_BLADES);
        xSemaphoreTake(rpm_mutex, portMAX_DELAY);
        current_rpm = rpm;
        xSemaphoreGive(rpm_mutex);
    }
}

static void analysis_task(void *param)
{
    (void)param;
    static vibration_sample_t samples[FFT_MAX];
    static float re[FFT_MAX];
    static float im[FFT_MAX];
    static float axis_x[FFT_MAX];
    static float axis_y[FFT_MAX];
    static float axis_z[FFT_MAX];

    while (1) {
        uint32_t window_start_us = (uint32_t)esp_timer_get_time();
        int64_t next_us = (int64_t)window_start_us;
        bool ok = true;
        for (uint32_t i = 0; i < fft_size; i++) {
            wait_until_us(next_us);
            next_us += SAMPLE_PERIOD_US;
            if (adxl_read_sample(&samples[i]) != ESP_OK) {
                ok = false;
                break;
            }
        }
        if (!ok) {
            ESP_LOGW(TAG, "ADXL345 sample read failed");
            continue;
        }

        xSemaphoreTake(rpm_mutex, portMAX_DELAY);
        float rpm = current_rpm;
        xSemaphoreGive(rpm_mutex);

        uint32_t bin = 0;
        if (rpm > 0.0f) {
            bin = (uint32_t)lroundf((rpm / 60.0f) * ((float)fft_size /
                                                      (float)SAMPLE_RATE_HZ));
            if (bin > fft_size / 2) {
                bin = fft_size / 2;
            }
        }

        float one_x_g = 0.0f;
        if (bin > 0) {
            for (uint32_t i = 0; i < fft_size; i++) {
                axis_x[i] = samples[i].x_g;
                axis_y[i] = samples[i].y_g;
                axis_z[i] = samples[i].z_g;
            }
            float amp_x = axis_amplitude_at_bin(axis_x, fft_size, bin, re, im);
            float amp_y = axis_amplitude_at_bin(axis_y, fft_size, bin, re, im);
            float amp_z = axis_amplitude_at_bin(axis_z, fft_size, bin, re, im);
            one_x_g = sqrtf(amp_x * amp_x + amp_y * amp_y + amp_z * amp_z);
        }

        float baseline_g = (float)CONFIG_MOTOR_BASELINE_G / 1000.0f;
        health_report_t report = {
            .rpm = rpm,
            .one_x_g = one_x_g,
            .baseline_g = baseline_g,
            .ratio = one_x_g / baseline_g,
            .imbalance = one_x_g > baseline_g,
            .window_start_us = window_start_us,
        };
        ESP_LOGI(TAG, "rpm=%.1f 1x=%.4f g baseline=%.4f g ratio=%.2f status=%s",
                 report.rpm, report.one_x_g, report.baseline_g, report.ratio,
                 report.imbalance ? "IMBALANCE" : "OK");
    }
}

static esp_err_t init_adxl345(void)
{
    spi_bus_config_t bus_config = {
        .miso_io_num = CONFIG_MOTOR_ADXL_MISO_GPIO,
        .mosi_io_num = CONFIG_MOTOR_ADXL_MOSI_GPIO,
        .sclk_io_num = CONFIG_MOTOR_ADXL_SCK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 16,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_config,
                                       SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev_config = {
        .mode = 3,
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = CONFIG_MOTOR_ADXL_CLOCK_HZ,
        .spics_io_num = CONFIG_MOTOR_ADXL_CS_GPIO,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_config, &dev_handle));

    uint8_t devid = 0;
    esp_err_t ret = spi_read_reg(REG_DEVID, &devid, 1);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "ADXL345 DEVID read failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "ADXL345 DEVID 0x%02X", devid);
    if (devid != DEVID_EXPECTED) {
        ESP_LOGW(TAG, "ADXL345 DEVID 0x%02X, expected 0x%02X", devid,
                 DEVID_EXPECTED);
    }

    ESP_ERROR_CHECK(spi_write_reg(REG_DATA_FORMAT,
                                  (uint8_t)(0x08U | CONFIG_MOTOR_ADXL_RANGE)));
    ESP_ERROR_CHECK(spi_write_reg(REG_BW_RATE, BW_RATE_400HZ));
    ESP_ERROR_CHECK(spi_write_reg(REG_POWER_CTL, 0x08));
    return ESP_OK;
}

static esp_err_t init_tach(void)
{
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_NEGEDGE,
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = 1ULL << CONFIG_MOTOR_TACH_GPIO,
        .pull_up_en = 1,
        .pull_down_en = 0,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));
    ESP_ERROR_CHECK(gpio_install_isr_service(0));
    ESP_ERROR_CHECK(gpio_isr_handler_add(CONFIG_MOTOR_TACH_GPIO,
                                         tach_isr_handler, NULL));
    return ESP_OK;
}

void app_main(void)
{
    if (!is_power_of_two(CONFIG_MOTOR_FFT_SIZE)) {
        ESP_LOGW(TAG, "FFT size %d is not a power of two, falling back to 256",
                 CONFIG_MOTOR_FFT_SIZE);
        fft_size = 256;
    }

    tach_mutex = xSemaphoreCreateMutex();
    rpm_mutex = xSemaphoreCreateMutex();
    if (!tach_mutex || !rpm_mutex) {
        ESP_LOGE(TAG, "Mutex creation failed");
        return;
    }

    ESP_ERROR_CHECK(init_adxl345());
    ESP_ERROR_CHECK(init_tach());

    ESP_LOGI(TAG, "Motor monitor ready: SCK GPIO %d, MOSI %d, MISO %d, CS %d, "
             "%d Hz, range %d, tach GPIO %d, blades %d, FFT %lu @ %d Hz, "
             "baseline %.3f g",
             CONFIG_MOTOR_ADXL_SCK_GPIO, CONFIG_MOTOR_ADXL_MOSI_GPIO,
             CONFIG_MOTOR_ADXL_MISO_GPIO, CONFIG_MOTOR_ADXL_CS_GPIO,
             CONFIG_MOTOR_ADXL_CLOCK_HZ, CONFIG_MOTOR_ADXL_RANGE,
             CONFIG_MOTOR_TACH_GPIO, CONFIG_MOTOR_BLADES,
             (unsigned long)fft_size, SAMPLE_RATE_HZ,
             (float)CONFIG_MOTOR_BASELINE_G / 1000.0f);

    xTaskCreate(tach_task, "tach", 2048, NULL, 5, NULL);
    xTaskCreate(analysis_task, "analysis", 8192, NULL, 6, NULL);
}
