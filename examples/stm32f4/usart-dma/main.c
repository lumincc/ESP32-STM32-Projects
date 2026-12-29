#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static volatile uint8_t rx_done;
static volatile uint8_t tx_done;
static uint8_t rx_buffer[16];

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
}

void DMA2_Stream7_IRQHandler(void)
{
    HAL_DMA_IRQHandler(uart_handle.hdmatx);
}

void DMA2_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(uart_handle.hdmarx);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart->Instance == USART1) {
        tx_done = 1U;
    }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart->Instance == USART1) {
        rx_done = 1U;
    }
}

static void print_hex(uint8_t v)
{
    const char *hex = "0123456789ABCDEF";
    char buf[3];
    buf[0] = hex[(v >> 4) & 0xFU];
    buf[1] = hex[v & 0xFU];
    buf[2] = '\n';
    HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 3U, HAL_MAX_DELAY);
}

int main(void)
{
    HAL_Init();
    uart_init();

    static const char banner[] = "usart-dma ready\n";
    HAL_UART_Transmit_DMA(&uart_handle, (uint8_t *)banner, (uint16_t)(sizeof(banner) - 1U));
    while (!tx_done) {
        HAL_Delay(10);
    }

    uart_write("rx arm\n");
    HAL_UART_Receive_DMA(&uart_handle, rx_buffer, sizeof(rx_buffer));
    while (!rx_done) {
        HAL_Delay(10);
    }

    uart_write("rx[0]=0x");
    print_hex(rx_buffer[0]);
    uart_write("rx[1]=0x");
    print_hex(rx_buffer[1]);
    uart_write("usart-dma done\n");

    for (;;) {
        HAL_Delay(100);
    }
}
