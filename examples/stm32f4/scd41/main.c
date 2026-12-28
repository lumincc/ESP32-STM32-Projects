#include "stm32f4xx_hal.h"
#include <string.h>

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
    gpio.Pin = GPIO_PIN_8;
    HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = GPIO_PIN_9;
    HAL_GPIO_Init(GPIOB, &gpio);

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

#define SCD41_ADDR (0x62U << 1)

static HAL_StatusTypeDef scd41_send(uint16_t cmd)
{
    uint8_t buf[2] = {(uint8_t)(cmd >> 8), (uint8_t)(cmd & 0xFFU)};
    return HAL_I2C_Master_Transmit(&i2c_handle, SCD41_ADDR, buf, 2U, 100U);
}

static HAL_StatusTypeDef scd41_read(uint8_t *buf, uint16_t len)
{
    return HAL_I2C_Master_Receive(&i2c_handle, SCD41_ADDR, buf, len, 100U);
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
    uart_write("scd41 start\n");

    if (HAL_I2C_IsDeviceReady(&i2c_handle, SCD41_ADDR, 2U, 100U) != HAL_OK) {
        uart_write("no device\n");
        for (;;) {
            HAL_Delay(100);
        }
    }

    if (scd41_send(0x0010U) != HAL_OK) {
        uart_write("start fail\n");
    } else {
        uart_write("measuring\n");
    }

    for (;;) {
        HAL_Delay(5000);
        if (scd41_send(0x1003U) != HAL_OK) {
            uart_write("read cmd fail\n");
            continue;
        }
        HAL_Delay(50);
        uint8_t data[6] = {0, 0, 0, 0, 0, 0};
        if (scd41_read(data, 6U) != HAL_OK) {
            uart_write("read fail\n");
            continue;
        }
        uint16_t co2 = (uint16_t)((uint16_t)data[0] << 8 | data[1]);
        uint16_t rh_x10 = (uint16_t)((uint16_t)data[2] << 8 | data[3]);
        int16_t t_x10 = (int16_t)((uint16_t)data[4] << 8 | data[5]);
        uart_write("co2=");
        print_u16(co2);
        uart_write("rh_x10=");
        print_u16(rh_x10);
        uart_write("t_x10=");
        print_signed(t_x10);
    }
}
