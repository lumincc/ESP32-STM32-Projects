#include "stm32f4xx_hal.h"

/* Skeleton only. Not built: arm-none-eabi-gcc and STM32Cube/HAL were not found
 * locally. See docs/decisions/lane-stm32.md. */

static void clock_init(void)
{
    HAL_Init();
}

static UART_HandleTypeDef uart_echo_handle;

static void uart_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF_7;

    gpio.Pin = GPIO_PIN_2;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_3;
    HAL_GPIO_Init(GPIOA, &gpio);

    uart_echo_handle.Instance = USART2;
    uart_echo_handle.Init.BaudRate = 115200;
    uart_echo_handle.Init.WordLength = UART_WORDLENGTH_8B;
    uart_echo_handle.Init.StopBits = UART_STOPBITS_1;
    uart_echo_handle.Init.Parity = UART_PARITY_NONE;
    uart_echo_handle.Init.Mode = UART_MODE_TX_RX;
    uart_echo_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    uart_echo_handle.Init.OverrunDetectMode = UART_OVERRUN_DETECT_DISABLE;
    uart_echo_handle.Init.TxFifoThreshold = UART_TXFIFO_THRESHOLD_1_4;
    uart_echo_handle.Init.RxFifoThreshold = UART_RXFIFO_THRESHOLD_1_4;
    HAL_UART_Init(&uart_echo_handle);
}

int main(void)
{
    clock_init();
    uart_init();

    for (;;) {
        uint8_t byte = 0;
        if (HAL_UART_Receive(&uart_echo_handle, &byte, 1, HAL_MAX_DELAY) == HAL_OK) {
            HAL_UART_Transmit(&uart_echo_handle, &byte, 1, HAL_MAX_DELAY);
        }
    }
}
