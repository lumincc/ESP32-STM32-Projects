#include <math.h>
#include <stdint.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "mpu6050";

#define REG_WHO_AM_I 0x75
#define REG_PWR_MGMT_1 0x6B
#define REG_ACCEL_XOUT_H 0x3B
#define REG_GYRO_XOUT_H 0x43
#define REG_TEMP_H 0x4B
#define REG_GYRO_CONFIG 0x1B
#define REG_ACCEL_CONFIG 0x1C
#define REG_CONFIG 0x1A
#define TIMEOUT_MS 1000

#define ACCEL_SCALE 16384.0f
#define GYRO_SCALE 131.0f

static i2c_master_dev_handle_t dev_handle;

static esp_err_t reg_read(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(dev_handle, &reg, 1, data, len,
                                       TIMEOUT_MS / portTICK_PERIOD_MS);
}

static esp_err_t reg_write(uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = {reg, value};
    return i2c_master_transmit(dev_handle, buf, sizeof(buf),
                               TIMEOUT_MS / portTICK_PERIOD_MS);
}

static int16_t be16(const uint8_t *p)
{
    return (int16_t)((uint16_t)p[0] << 8 | p[1]);
}

static float complementary_angle(float acc_angle, float gyro_rate,
                                 float prev, float alpha, float dt)
{
    return alpha * (prev + gyro_rate * dt) + (1.0f - alpha) * acc_angle;
}

void app_main(void)
{
    i2c_master_bus_handle_t bus_handle;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_MPU6050_SDA_GPIO,
        .scl_io_num = CONFIG_MPU6050_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_handle));

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_MPU6050_I2C_ADDR,
        .scl_speed_hz = CONFIG_MPU6050_I2C_FREQUENCY_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_config,
                                              &dev_handle));

    uint8_t who = 0;
    ESP_ERROR_CHECK(reg_read(REG_WHO_AM_I, &who, 1));
    ESP_LOGI(TAG, "WHO_AM_I=0x%02X (expect 0x68), addr 0x%02X",
             who, CONFIG_MPU6050_I2C_ADDR);

    ESP_ERROR_CHECK(reg_write(REG_PWR_MGMT_1, 0));
    ESP_ERROR_CHECK(reg_write(REG_CONFIG, 0x03));
    ESP_ERROR_CHECK(reg_write(REG_ACCEL_CONFIG, 0x00));
    ESP_ERROR_CHECK(reg_write(REG_GYRO_CONFIG, 0x00));
    vTaskDelay(pdMS_TO_TICKS(50));

    float dt = 1.0f / CONFIG_MPU6050_SAMPLE_HZ;
    float alpha = 0.98f;
    float roll = 0.0f, pitch = 0.0f;
    int32_t gyro_offset[3] = {0, 0, 0};

    ESP_LOGI(TAG, "Calibrating gyro, %d samples at %d Hz...",
             CONFIG_MPU6050_CALIB_SAMPLES, CONFIG_MPU6050_SAMPLE_HZ);
    for (int i = 0; i < CONFIG_MPU6050_CALIB_SAMPLES; i++) {
        uint8_t raw[14];
        ESP_ERROR_CHECK(reg_read(REG_ACCEL_XOUT_H, raw, sizeof(raw)));
        gyro_offset[0] += be16(&raw[8]);
        gyro_offset[1] += be16(&raw[10]);
        gyro_offset[2] += be16(&raw[12]);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    for (int i = 0; i < 3; i++) {
        gyro_offset[i] /= CONFIG_MPU6050_CALIB_SAMPLES;
    }
    ESP_LOGI(TAG, "Gyro offsets: X %d, Y %d, Z %d", gyro_offset[0],
             gyro_offset[1], gyro_offset[2]);

    int print_ms = 500;
    int delay_ms = 1000 / CONFIG_MPU6050_SAMPLE_HZ;
    while (1) {
        uint8_t raw[14];
        if (reg_read(REG_ACCEL_XOUT_H, raw, sizeof(raw)) != ESP_OK) {
            ESP_LOGW(TAG, "MPU6050 read failed");
            vTaskDelay(pdMS_TO_TICKS(delay_ms));
            continue;
        }
        float ax = be16(raw) / ACCEL_SCALE;
        float ay = be16(raw + 2) / ACCEL_SCALE;
        float az = be16(raw + 4) / ACCEL_SCALE;
        float gx = (be16(raw + 8) - gyro_offset[0]) / GYRO_SCALE;
        float gy = (be16(raw + 10) - gyro_offset[1]) / GYRO_SCALE;
        float temp_c = be16(raw + 6) / 340.0f + 36.5f;

        float acc_roll = atan2f(ay, az) * 57.29578f;
        float acc_pitch = atan2f(-ax, az) * 57.29578f;
        roll = complementary_angle(acc_roll, gx, roll, alpha, dt);
        pitch = complementary_angle(acc_pitch, gy, pitch, alpha, dt);
        static int elapsed_ms = 0;
        if (elapsed_ms >= print_ms) {
            ESP_LOGI(TAG,
                     "roll %.1f pitch %.1f temp %.1f C (ax %.2f ay %.2f az %.2f)",
                     roll, pitch, temp_c, ax, ay, az);
            elapsed_ms = 0;
        }
        elapsed_ms += delay_ms;
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}
