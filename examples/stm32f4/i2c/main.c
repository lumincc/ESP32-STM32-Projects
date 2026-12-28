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

static void i2c_init(void)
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

static void print_hex(uint16_t addr7)
{
    char buf[8];
    buf[0] = '0'; buf[1] = 'x';
    const char *hex = "0123456789ABCDEF";
    buf[2] = hex[(addr7 >> 4) & 0xFU];
    buf[3] = hex[addr7 & 0xFU];
    buf[4] = '\n';
    HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 5U, HAL_MAX_DELAY);
}

int main(void)
{
    HAL_Init();
    uart_init();
    i2c_init();
    uart_write("scan 0x20-0x7F\n");

    uint32_t found = 0U;
    for (uint32_t addr = 0x20U; addr <= 0x7FU; addr++) {
        if (HAL_I2C_IsDeviceReady(&i2c_handle, (uint16_t)(addr << 1), 2U, 10U) == HAL_OK) {
            found++;
            uart_write("found ");
            print_hex((uint16_t)addr);
        }
    }
    if (found == 0U) {
        uart_write("none\n");
    }
    uart_write("done\n");

    for (;;) {
        HAL_Delay(100);
    }
}
