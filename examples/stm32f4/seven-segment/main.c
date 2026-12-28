#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;

/* Common-cathode segment mapping: bit 0=a, 1=b, 2=c, 3=d, 4=e, 5=f, 6=g. */
static const uint8_t digit_segments[10] = {
    0x3FU, /* 0: abcdef */
    0x06U, /* 1: bc */
    0x5BU, /* 2: abged */
    0x4FU, /* 3: abgcd */
    0x66U, /* 4: fgbc */
    0x6DU, /* 5: afgcd */
    0x7DU, /* 6: afgced */
    0x07U, /* 7: abc */
    0x7FU, /* 8: abcdefg */
    0x6FU  /* 9: abfgcd */
};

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

static void segments_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_8;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_8, GPIO_PIN_RESET);
}

static void show_digit(uint8_t digit)
{
    uint8_t mask = digit_segments[digit % 10U];
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, (mask & 0x01U) ? GPIO_PIN_SET : GPIO_PIN_RESET); /* a */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, (mask & 0x02U) ? GPIO_PIN_SET : GPIO_PIN_RESET); /* b */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, (mask & 0x04U) ? GPIO_PIN_SET : GPIO_PIN_RESET); /* c */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, (mask & 0x08U) ? GPIO_PIN_SET : GPIO_PIN_RESET); /* d */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_6, (mask & 0x10U) ? GPIO_PIN_SET : GPIO_PIN_RESET); /* e */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_7, (mask & 0x20U) ? GPIO_PIN_SET : GPIO_PIN_RESET); /* f */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, (mask & 0x40U) ? GPIO_PIN_SET : GPIO_PIN_RESET); /* g */
}

int main(void)
{
    HAL_Init();
    uart_init();
    segments_init();
    uart_write("seven-segment ready\n");

    uint8_t digit = 0U;
    for (;;) {
        show_digit(digit);
        char buf[3];
        buf[0] = 'd';
        buf[1] = (char)('0' + digit);
        buf[2] = '\n';
        uart_write("digit=");
        HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 3U, HAL_MAX_DELAY);
        digit = (uint8_t)((digit + 1U) % 10U);
        HAL_Delay(1000);
    }
}
