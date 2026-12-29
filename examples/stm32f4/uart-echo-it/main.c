#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static volatile uint8_t rx_byte;
static volatile uint8_t pending_byte;
static volatile uint8_t tx_busy;
static volatile uint32_t echo_count;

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
    gpio.Alternate = GPIO_AF7_USART1;
    gpio.Pin = GPIO_PIN_9;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_10;
    HAL_GPIO_Init(GPIOA, &gpio);

    uart_handle.Instance = USART1;
    uart_handle.Init.BaudRate = 115200;
    uart_handle.Init.WordLength = UART_WORDLENGTH_8B;
    uart_handle.Init.StopBits = UART_STOPBITS_1;
    uart_handle.Init.Parity = UART_PARITY_NONE;
    uart_handle.Init.Mode = UART_MODE_TX_RX;
    uart_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    HAL_UART_Init(&uart_handle);
    HAL_NVIC_SetPriority(USART1_IRQn, 2U, 0U);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    HAL_UART_Receive_IT(&uart_handle, (uint8_t *)&rx_byte, 1U);
}

void USART1_IRQHandler(void)
{
    HAL_UART_IRQHandler(&uart_handle);
}

static void start_echo(void)
{
    if (!tx_busy) {
        tx_busy = 1U;
        HAL_UART_Transmit_IT(&uart_handle, &pending_byte, 1U);
    }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart->Instance != USART1) {
        return;
    }
    pending_byte = rx_byte;
    echo_count++;
    start_echo();
    HAL_UART_Receive_IT(&uart_handle, (uint8_t *)&rx_byte, 1U);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart->Instance != USART1) {
        return;
    }
    tx_busy = 0U;
    if (echo_count > 0U) {
        /* A byte may have arrived while the previous echo was sending. */
        start_echo();
    }
}

int main(void)
{
    HAL_Init();
    uart_init();
    uart_write("uart-echo-it ready\n");

    for (;;) {
        HAL_Delay(100);
    }
}
