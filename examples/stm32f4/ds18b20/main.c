#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;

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

static void ds18b20_gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
}

static void ow_set_low(void)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
}

static void ow_set_high(void)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
}

static void ow_delay_us(uint32_t us)
{
    uint32_t start = HAL_GetTick();
    while ((HAL_GetTick() - start) < (us / 1000U)) {
        __NOP();
    }
    if (us < 1000U) {
        uint32_t cycles = us * 84U;
        uint32_t i;
        for (i = 0U; i < cycles; i++) {
            __NOP();
        }
    }
}

static uint8_t ow_reset(void)
{
    ow_set_low();
    ow_delay_us(500U);
    ow_set_high();
    ow_delay_us(70U);
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);
    ow_delay_us(60U);
    uint8_t presence = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) ? 0U : 1U;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    HAL_GPIO_Init(GPIOA, &gpio);
    ow_set_high();
    return presence;
}

static void ow_write_bit(uint8_t bit)
{
    ow_set_low();
    ow_delay_us(10U);
    if (bit) {
        ow_set_high();
    }
    ow_delay_us(60U);
    ow_set_high();
    ow_delay_us(10U);
}

static uint8_t ow_read_bit(void)
{
    ow_set_low();
    ow_delay_us(10U);
    ow_set_high();
    ow_delay_us(20U);
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);
    ow_delay_us(10U);
    uint8_t bit = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) ? 1U : 0U;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    HAL_GPIO_Init(GPIOA, &gpio);
    ow_delay_us(50U);
    return bit;
}

static void ow_write_byte(uint8_t value)
{
    uint32_t i;
    for (i = 0U; i < 8U; i++) {
        ow_write_bit((uint8_t)((value >> i) & 1U));
    }
}

static uint8_t ow_read_byte(void)
{
    uint8_t value = 0U;
    uint32_t i;
    for (i = 0U; i < 8U; i++) {
        value |= (uint8_t)(ow_read_bit() << i);
    }
    return value;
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

int main(void)
{
    HAL_Init();
    uart_init();
    ds18b20_gpio_init();
    uart_write("ds18b20 ready\n");

    for (;;) {
        if (!ow_reset()) {
            uart_write("no device\n");
            HAL_Delay(1000);
            continue;
        }
        ow_write_byte(0xCCU);
        ow_write_byte(0x44U);
        HAL_Delay(1000);
        ow_reset();
        ow_write_byte(0xCCU);
        ow_write_byte(0xBEU);
        uint8_t low = ow_read_byte();
        uint8_t high = ow_read_byte();
        int16_t temp_x16 = (int16_t)((uint16_t)high << 8 | low);
        int16_t temp_x10 = (int16_t)((temp_x16 * 10) / 16);
        uart_write("temp_x10=");
        if (temp_x10 < 0) {
            uart_write("-");
            print_u16((uint16_t)(-temp_x10));
        } else {
            print_u16((uint16_t)temp_x10);
        }
        HAL_Delay(2000);
    }
}
