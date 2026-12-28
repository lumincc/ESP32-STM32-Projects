#include "stm32f4xx_hal.h"
#include <string.h>
#include <math.h>

static float my_sqrt(float x)
{
    if (x <= 0.0f) { return 0.0f; }
    float y = x * 0.5f + 0.5f;
    uint32_t i;
    for (i = 0U; i < 5U; i++) {
        y = 0.5f * (y + x / y);
    }
    return y;
}

static float my_asin(float x)
{
    if (x > 1.0f) { return 1.5707963f; }
    if (x < -1.0f) { return -1.5707963f; }
    float y = x;
    float term = x;
    float coeff = 1.0f;
    uint32_t i;
    for (i = 1U; i < 8U; i++) {
        coeff *= (float)((2U * i) * (2U * i + 1U)) / ((float)((2U * i + 1U) * (2U * i + 2U)));
        term *= x * x;
        y += coeff * term;
    }
    return y;
}

static float my_atan(float x)
{
    if (x > 1.0f) { return 1.5707963f - 1.0f / x; }
    if (x < -1.0f) { return -1.5707963f - 1.0f / x; }
    float y = x;
    float term = x;
    float coeff = 1.0f;
    uint32_t i;
    for (i = 1U; i < 8U; i++) {
        coeff *= (float)(2U * i) / (float)(2U * i + 1U);
        term *= -x * x;
        y += coeff * term;
    }
    return y;
}

static UART_HandleTypeDef uart_handle;
static I2C_HandleTypeDef i2c_handle;

static void uart_write(const char *text)
{
    HAL_UART_Transmit(&uart_handle, (uint8_t *)text, (uint16_t)strlen(text), HAL_MAX_DELAY);
}

static void uart_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    gpio.Pin = GPIO_PIN_2;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_3;
    HAL_GPIO_Init(GPIOA, &gpio);

    uart_handle.Instance = USART2;
    uart_handle.Init.BaudRate = 115200;
    uart_handle.Init.WordLength = UART_WORDLENGTH_8B;
    uart_handle.Init.StopBits = UART_STOPBITS_1;
    uart_handle.Init.Parity = UART_PARITY_NONE;
    uart_handle.Init.Mode = UART_MODE_TX_RX;
    uart_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    HAL_UART_Init(&uart_handle);
}

static void i2c1_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;
    gpio.Pin = GPIO_PIN_6;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_7;
    HAL_GPIO_Init(GPIOA, &gpio);

    i2c_handle.Instance = I2C1;
    i2c_handle.Init.ClockSpeed = 100000U;
    i2c_handle.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    i2c_handle.Init.DutyCycle = I2C_DUTYCYCLE_2;
    i2c_handle.Init.OwnAddress1 = 0U;
    i2c_handle.Init.OwnAddress2 = 0U;
    i2c_handle.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    i2c_handle.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(&i2c_handle);
}

#define MPU9250_ADDR (0x68U << 1)

static HAL_StatusTypeDef mpu_read(uint8_t reg, uint8_t *buf, uint16_t len)
{
    return HAL_I2C_Mem_Read(&i2c_handle, MPU9250_ADDR, reg, I2C_MEMADD_SIZE_8BIT, buf, len, 100U);
}

static HAL_StatusTypeDef mpu_write(uint8_t reg, uint8_t value)
{
    return HAL_I2C_Mem_Write(&i2c_handle, MPU9250_ADDR, reg, I2C_MEMADD_SIZE_8BIT, &value, 1U, 100U);
}

static int16_t be16(const uint8_t *p)
{
    return (int16_t)((uint16_t)((uint16_t)p[0] << 8) | p[1]);
}

static void print_fixed(float v)
{
    char buf[16];
    int32_t scaled = (int32_t)(v * 1000.0f);
    int32_t sign = (scaled < 0) ? -1 : 1;
    uint32_t mag = (uint32_t)(scaled * sign);
    buf[0] = (sign < 0) ? '-' : '+';
    buf[1] = (char)('0' + ((mag / 1000U) % 10U));
    buf[2] = (char)('0' + ((mag / 100U) % 10U));
    buf[3] = (char)('0' + ((mag / 10U) % 10U));
    buf[4] = '.';
    buf[5] = (char)('0' + (mag % 10U));
    buf[6] = '\n';
    HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 7U, HAL_MAX_DELAY);
}

static void madgwick_update(float ax, float ay, float az, float gx, float gy, float gz,
                            float *q0, float *q1, float *q2, float *q3)
{
    float norm = my_sqrt(ax * ax + ay * ay + az * az);
    if (norm > 0.0f) {
        ax /= norm;
        ay /= norm;
        az /= norm;
    }
    float q0n = *q0;
    float q1n = *q1;
    float q2n = *q2;
    float q3n = *q3;
    float gx_rad = gx * 0.017453292f;
    float gy_rad = gy * 0.017453292f;
    float gz_rad = gz * 0.017453292f;
    float half_dt = 0.005f;
    float dq0 = 0.5f * (-q1n * gx_rad - q2n * gy_rad - q3n * gz_rad);
    float dq1 = 0.5f * (q0n * gx_rad + q2n * gz_rad - q3n * gy_rad);
    float dq2 = 0.5f * (q0n * gy_rad - q1n * gz_rad + q3n * gx_rad);
    float dq3 = 0.5f * (q0n * gz_rad + q1n * gy_rad - q2n * gx_rad);
    float beta = 0.02f;
    float vx = q1n * q3n - q0n * q2n;
    float vy = q0n * q1n + q2n * q3n;
    float vz = q0n * q0n - q1n * q1n - q2n * q2n + q3n * q3n;
    float ex = (ay * vz - az * vy) * beta;
    float ey = (az * vx - ax * vz) * beta;
    float ez = (ax * vy - ay * vx) * beta;
    q0n += (dq0 + ex * q0n + ey * q1n + ez * q2n) * 2.0f * half_dt * 0.01f;
    q1n += (dq1 + ex * q1n + ey * q2n + ez * q3n) * 2.0f * half_dt * 0.01f;
    q2n += (dq2 + ex * q2n + ey * q3n + ez * q0n) * 2.0f * half_dt * 0.01f;
    q3n += (dq3 + ex * q3n + ey * q0n + ez * q1n) * 2.0f * half_dt * 0.01f;
    float qnorm = my_sqrt(q0n * q0n + q1n * q1n + q2n * q2n + q3n * q3n);
    if (qnorm > 0.0f) {
        *q0 = q0n / qnorm;
        *q1 = q1n / qnorm;
        *q2 = q2n / qnorm;
        *q3 = q3n / qnorm;
    } else {
        *q0 = 1.0f;
        *q1 = 0.0f;
        *q2 = 0.0f;
        *q3 = 0.0f;
    }
    (void)ax;
    (void)ay;
    (void)az;
}

int main(void)
{
    HAL_Init();
    uart_init();
    i2c1_init();
    uart_write("mpu9250 start\n");

    uint8_t who = 0U;
    if (mpu_read(0x75U, &who, 1U) != HAL_OK || who != 0x71U) {
        uart_write("no device\n");
        for (;;) {
            HAL_Delay(100);
        }
    }
    uart_write("who=0x71\n");

    mpu_write(0x6BU, 0x00U);
    mpu_write(0x1BU, 0x00U);
    mpu_write(0x1AU, 0x00U);
    mpu_write(0x37U, 0x02U);

    float q0 = 1.0f;
    float q1 = 0.0f;
    float q2 = 0.0f;
    float q3 = 0.0f;

    for (;;) {
        uint8_t raw[14] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        if (mpu_read(0x3BU, raw, 14U) != HAL_OK) {
            uart_write("read fail\n");
            HAL_Delay(100);
            continue;
        }
        float ax = (float)be16(raw + 0) / 16384.0f;
        float ay = (float)be16(raw + 2) / 16384.0f;
        float az = (float)be16(raw + 4) / 16384.0f;
        float gx = (float)be16(raw + 8) / 131.0f;
        float gy = (float)be16(raw + 10) / 131.0f;
        float gz = (float)be16(raw + 12) / 131.0f;
        madgwick_update(ax, ay, az, gx, gy, gz, &q0, &q1, &q2, &q3);
        float pitch = 57.2958f * (float)my_asin(-2.0f * (q1 * q3 + q0 * q2));
        float roll_num = 2.0f * (q0 * q1 + q2 * q3); float roll_den = q0 * q0 - q1 * q1 - q2 * q2 + q3 * q3; float roll = 57.2958f * (float)my_atan(roll_num / roll_den) + ((roll_den < 0.0f) ? 180.0f : 0.0f);
        float yaw_num = 2.0f * (q1 * q2 + q0 * q3); float yaw_den = q0 * q0 + q1 * q1 - q2 * q2 - q3 * q3; float yaw = 57.2958f * (float)my_atan(yaw_num / yaw_den) + ((yaw_den < 0.0f) ? 180.0f : 0.0f);
        uart_write("pitch=");
        print_fixed(pitch);
        uart_write("roll=");
        print_fixed(roll);
        uart_write("yaw=");
        print_fixed(yaw);
        HAL_Delay(100);
    }
}
