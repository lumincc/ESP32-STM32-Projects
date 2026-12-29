#include "stm32f4xx_hal.h"
#include <string.h>

#define BNO055_ADDR (0x29U << 1)
#define BNO055_PAGE0 (0x00U)
#define BNO055_CHIP_ID (0x0AU)
#define BNO055_ACCEL (0x08U)
#define BNO055_GYRO (0x0EU)
#define BNO055_TEMP (0x15U)
#define BNO055_EULER (0x1AU)
#define BNO055_QUAT (0x20U)

static UART_HandleTypeDef uart_handle;
static I2C_HandleTypeDef hi2c1;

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

    hi2c1.Instance = I2C1;
    hi2c1.Init.ClockSpeed = 100000U;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1 = 0U;
    hi2c1.Init.OwnAddress2 = 0U;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(&hi2c1);
}

static HAL_StatusTypeDef bno055_read(uint8_t reg, uint8_t *buf, uint16_t len)
{
    return HAL_I2C_Mem_Read(&hi2c1, BNO055_ADDR, reg, I2C_MEMADD_SIZE_8BIT, buf, len, 100U);
}

static int16_t le16(const uint8_t *p)
{
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static void print_u16(uint16_t v)
{
    char buf[6];
    buf[0] = (char)('0' + ((v / 10000U) % 10U));
    buf[1] = (char)('0' + ((v / 1000U) % 10U));
    buf[2] = (char)('0' + ((v / 100U) % 10U));
    buf[3] = (char)('0' + ((v / 10U) % 10U));
    buf[4] = (char)('0' + (v % 10U));
    buf[5] = '\n';
    HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 6U, HAL_MAX_DELAY);
}

static void print_signed(int16_t v)
{
    if (v < 0) {
        uart_write("-");
        print_u16((uint16_t)(-v));
    } else {
        print_u16((uint16_t)v);
    }
}

int main(void)
{
    HAL_Init();
    uart_init();
    i2c1_init();
    uart_write("bno055 ready\n");

    if (HAL_I2C_IsDeviceReady(&hi2c1, BNO055_ADDR, 2U, 100U) != HAL_OK) {
        uart_write("no device\n");
        for (;;) {
            HAL_Delay(100);
        }
    }

    uint8_t chip_id = 0U;
    if (bno055_read(BNO055_CHIP_ID, &chip_id, 1U) != HAL_OK || chip_id != 0x0AU) {
        uart_write("bad chip id\n");
        for (;;) {
            HAL_Delay(100);
        }
    }

    for (;;) {
        uint8_t buf[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        if (bno055_read(BNO055_ACCEL, buf, 6U) != HAL_OK ||
            bno055_read(BNO055_GYRO, buf + 6U, 6U) != HAL_OK) {
            uart_write("read fail\n");
            HAL_Delay(200);
            continue;
        }
        uart_write("acc_x=");
        print_signed(le16(buf + 0));
        uart_write("acc_y=");
        print_signed(le16(buf + 2));
        uart_write("acc_z=");
        print_signed(le16(buf + 4));
        uart_write("gyro_x=");
        print_signed(le16(buf + 6));
        uart_write("gyro_y=");
        print_signed(le16(buf + 8));
        uart_write("gyro_z=");
        print_signed(le16(buf + 10));

        uint8_t tbuf[1] = {0};
        if (bno055_read(BNO055_TEMP, tbuf, 1U) == HAL_OK) {
            uart_write("temp_c=");
            print_signed((int16_t)(int8_t)tbuf[0]);
        }

        uint8_t ebuf[6] = {0, 0, 0, 0, 0, 0};
        if (bno055_read(BNO055_EULER, ebuf, 6U) == HAL_OK) {
            uart_write("heading=");
            print_u16((uint16_t)le16(ebuf + 0));
            uart_write("roll=");
            print_signed(le16(ebuf + 2));
            uart_write("pitch=");
            print_signed(le16(ebuf + 4));
        }

        uint8_t qbuf[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        if (bno055_read(BNO055_QUAT, qbuf, 8U) == HAL_OK) {
            uart_write("quat_w=");
            print_signed(le16(qbuf + 0));
            uart_write("quat_x=");
            print_signed(le16(qbuf + 2));
            uart_write("quat_y=");
            print_signed(le16(qbuf + 4));
            uart_write("quat_z=");
            print_signed(le16(qbuf + 6));
        }
        HAL_Delay(500);
    }
}
