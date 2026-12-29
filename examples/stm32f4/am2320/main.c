#include "stm32f4xx_hal.h"
#include <string.h>

#define AM2320_ADDR (0x23U << 1)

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
    gpio.Pin = GPIO_PIN_8;
    HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = GPIO_PIN_9;
    HAL_GPIO_Init(GPIOB, &gpio);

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

static HAL_StatusTypeDef am2320_Init(void)
{
    return HAL_I2C_IsDeviceReady(&hi2c1, AM2320_ADDR, 2U, 100U);
}

static HAL_StatusTypeDef am2320_GetTemperatureAndHumidity(uint16_t *humidity_x10, int16_t *temp_x10)
{
    uint8_t cmd[4] = {0x03U, 0x00U, 0x00U, 0x04U};
    if (HAL_I2C_Master_Transmit(&hi2c1, AM2320_ADDR, cmd, 4U, 100U) != HAL_OK) {
        return HAL_ERROR;
    }
    HAL_Delay(500);
    uint8_t data[4] = {0, 0, 0, 0};
    if (HAL_I2C_Master_Receive(&hi2c1, AM2320_ADDR, data, 4U, 100U) != HAL_OK) {
        return HAL_ERROR;
    }
    *humidity_x10 = (uint16_t)((uint16_t)data[0] << 8 | data[1]);
    *temp_x10 = (int16_t)((uint16_t)data[2] << 8 | data[3]);
    return HAL_OK;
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

    if (am2320_Init() != HAL_OK) {
        uart_write("no device\n");
        for (;;) {
            HAL_Delay(100);
        }
    }
    uart_write("am2320 ready\n");

    for (;;) {
        uint16_t rh = 0U;
        int16_t t = 0;
        if (am2320_GetTemperatureAndHumidity(&rh, &t) != HAL_OK) {
            uart_write("read fail\n");
            HAL_Delay(1000);
            continue;
        }
        uart_write("rh_x10=");
        print_u16(rh);
        uart_write("temp_x10=");
        print_signed(t);
        HAL_Delay(2000);
    }
}
