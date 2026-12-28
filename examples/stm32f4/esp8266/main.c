#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart1_handle; /* ESP8266 */
static UART_HandleTypeDef uart2_handle; /* debug/console */

static void debug_write(const char *text)
{
    HAL_UART_Transmit(&uart2_handle, (uint8_t *)text, (uint16_t)strlen(text), HAL_MAX_DELAY);
}

static void uart1_init(void)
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

    uart1_handle.Instance = USART1;
    uart1_handle.Init.BaudRate = 115200;
    uart1_handle.Init.WordLength = UART_WORDLENGTH_8B;
    uart1_handle.Init.StopBits = UART_STOPBITS_1;
    uart1_handle.Init.Parity = UART_PARITY_NONE;
    uart1_handle.Init.Mode = UART_MODE_TX_RX;
    uart1_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    HAL_UART_Init(&uart1_handle);
}

static void uart2_init(void)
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

    uart2_handle.Instance = USART2;
    uart2_handle.Init.BaudRate = 115200;
    uart2_handle.Init.WordLength = UART_WORDLENGTH_8B;
    uart2_handle.Init.StopBits = UART_STOPBITS_1;
    uart2_handle.Init.Parity = UART_PARITY_NONE;
    uart2_handle.Init.Mode = UART_MODE_TX_RX;
    uart2_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    HAL_UART_Init(&uart2_handle);
}

static void esp_write(const char *text)
{
    HAL_UART_Transmit(&uart1_handle, (uint8_t *)text, (uint16_t)strlen(text), HAL_MAX_DELAY);
}

static void esp_read_line(char *buf, uint16_t max_len)
{
    uint16_t i = 0U;
    while (i < (uint16_t)(max_len - 1U)) {
        uint8_t c = 0U;
        if (HAL_UART_Receive(&uart1_handle, &c, 1U, 100U) != HAL_OK) {
            break;
        }
        buf[i] = (char)c;
        i++;
        if (c == '\n') {
            break;
        }
    }
    buf[i] = '\0';
}

int main(void)
{
    HAL_Init();
    uart1_init();
    uart2_init();
    debug_write("esp8266 ready\n");

    esp_write("AT\r\n");
    char line[64];
    esp_read_line(line, 64U);
    debug_write(line);

    esp_write("AT+CWMODE=1\r\n");
    HAL_Delay(200);
    esp_write("AT+CWLAP\r\n");
    HAL_Delay(200);

    for (;;) {
        uint8_t c = 0U;
        if (HAL_UART_Receive(&uart1_handle, &c, 1U, 100U) == HAL_OK) {
            HAL_UART_Transmit(&uart2_handle, &c, 1U, HAL_MAX_DELAY);
        }
        if (HAL_UART_Receive(&uart2_handle, &c, 1U, 10U) == HAL_OK) {
            HAL_UART_Transmit(&uart1_handle, &c, 1U, HAL_MAX_DELAY);
        }
        HAL_Delay(10);
    }
}
