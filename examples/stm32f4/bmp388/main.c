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

static void i2c3_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF4_I2C3;
    gpio.Pin = GPIO_PIN_8;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_4;
    HAL_GPIO_Init(GPIOB, &gpio);

    i2c_handle.Instance = I2C3;
    i2c_handle.Init.ClockSpeed = 100000U;
    i2c_handle.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    i2c_handle.Init.DutyCycle = I2C_DUTYCYCLE_2;
    i2c_handle.Init.OwnAddress1 = 0U;
    i2c_handle.Init.OwnAddress2 = 0U;
    i2c_handle.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    i2c_handle.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(&i2c_handle);
}

static HAL_StatusTypeDef bmp388_write(uint8_t reg, uint8_t value)
{
    return HAL_I2C_Mem_Write(&i2c_handle, 0x76U << 1, reg, I2C_MEMADD_SIZE_8BIT, &value, 1U, 100U);
}

static HAL_StatusTypeDef bmp388_read(uint8_t reg, uint8_t *buf, uint16_t len)
{
    return HAL_I2C_Mem_Read(&i2c_handle, 0x76U << 1, reg, I2C_MEMADD_SIZE_8BIT, buf, len, 100U);
}

int main(void)
{
    HAL_Init();
    uart_init();
    i2c3_init();
    uart_write("bmp388 start\n");

    uint8_t chip_id = 0U;
    if (bmp388_read(0x00U, &chip_id, 1U) != HAL_OK) {
        uart_write("no device\n");
    } else {
        char buf[12];
        buf[0] = 'c'; buf[1] = 'h'; buf[2] = 'i'; buf[3] = 'p'; buf[4] = '_';
        buf[5] = 'i'; buf[6] = 'd'; buf[7] = '='; buf[8] = '0'; buf[9] = 'x';
        const char *hex = "0123456789ABCDEF";
        buf[10] = hex[(chip_id >> 4) & 0xFU];
        buf[11] = hex[chip_id & 0xFU];
        HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 12U, HAL_MAX_DELAY);
        uart_write("\n");
        bmp388_write(0x1C, 0x13U);
        uint8_t data[6] = {0, 0, 0, 0, 0, 0};
        if (bmp388_read(0x04U, data, 6U) == HAL_OK) {
            uart_write("raw ok\n");
        } else {
            uart_write("raw fail\n");
        }
    }

    for (;;) {
        HAL_Delay(100);
    }
}
