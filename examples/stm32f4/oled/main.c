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
    gpio.Pin = GPIO_PIN_6;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_7;
    HAL_GPIO_Init(GPIOA, &gpio);

    i2c_handle.Instance = I2C1;
    i2c_handle.Init.ClockSpeed = 400000U;
    i2c_handle.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    i2c_handle.Init.DutyCycle = I2C_DUTYCYCLE_2;
    i2c_handle.Init.OwnAddress1 = 0U;
    i2c_handle.Init.OwnAddress2 = 0U;
    i2c_handle.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    i2c_handle.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(&i2c_handle);
}

#define OLED_ADDR (0x3CU << 1)

static HAL_StatusTypeDef oled_write(uint8_t control, const uint8_t *data, uint16_t len)
{
    uint8_t buf[1025];
    buf[0] = control;
    uint16_t i;
    for (i = 0U; i < len; i++) {
        buf[i + 1U] = data[i];
    }
    return HAL_I2C_Master_Transmit(&i2c_handle, OLED_ADDR, buf, (uint16_t)(len + 1U), 100U);
}

static void oled_cmd(uint8_t command)
{
    oled_write(0x00U, &command, 1U);
}

static void oled_init(void)
{
    oled_cmd(0xAEU);
    oled_cmd(0x20U);
    oled_cmd(0x00U);
    oled_cmd(0x40U);
    oled_cmd(0xB0U);
    oled_cmd(0xA8U);
    oled_cmd(0x3FU);
    oled_cmd(0xA1U);
    oled_cmd(0xC8U);
    oled_cmd(0xDAU);
    oled_cmd(0x12U);
    oled_cmd(0x8DU);
    oled_cmd(0x04U);
    oled_cmd(0xA6U);
    oled_cmd(0x81U);
    oled_cmd(0xAFU);
    oled_cmd(0xAFU);
}

static void oled_clear(void)
{
    static uint8_t zeros[128 * 8] = {0};
    oled_cmd(0xB0U);
    oled_cmd(0x00U);
    oled_cmd(0x10U);
    oled_write(0x40U, zeros, (uint16_t)sizeof(zeros));
}

static void oled_draw_pixel(uint8_t x, uint8_t y, uint8_t on)
{
    uint8_t page = (uint8_t)(y >> 3);
    uint8_t mask = (uint8_t)(1U << (y & 7U));
    uint8_t data[2] = {0, 0};
    oled_cmd((uint8_t)(0xB0U | page));
    oled_cmd((uint8_t)(0x00U | (x & 0x0FU)));
    oled_cmd((uint8_t)(0x10U | (x >> 4)));
    data[0] = on ? mask : 0U;
    oled_write(0x40U, data, 1U);
}

static void oled_draw_border(void)
{
    uint8_t x;
    uint8_t y;
    for (x = 0U; x < 128U; x++) {
        oled_draw_pixel(x, 0U, 1U);
        oled_draw_pixel(x, 63U, 1U);
    }
    for (y = 0U; y < 64U; y++) {
        oled_draw_pixel(0U, y, 1U);
        oled_draw_pixel(127U, y, 1U);
    }
}

int main(void)
{
    HAL_Init();
    uart_init();
    i2c1_init();
    uart_write("oled ready\n");

    if (HAL_I2C_IsDeviceReady(&i2c_handle, OLED_ADDR, 2U, 100U) != HAL_OK) {
        uart_write("no device\n");
        for (;;) {
            HAL_Delay(100);
        }
    }
    oled_init();
    oled_clear();
    oled_draw_border();

    for (;;) {
        HAL_Delay(100);
    }
}
