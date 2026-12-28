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

static uint16_t read_line(char *buf, uint16_t max_len)
{
    uint16_t i = 0U;
    while (i < (uint16_t)(max_len - 1U)) {
        uint8_t c = 0U;
        if (HAL_UART_Receive(&uart_handle, &c, 1U, 100U) != HAL_OK) {
            break;
        }
        if (c == '\n') {
            break;
        }
        buf[i] = (char)c;
        i++;
    }
    buf[i] = '\0';
    return i;
}

static uint16_t parse_int(const char *text)
{
    while (*text != '\0' && *text != '-' && (*text < '0' || *text > '9')) {
        text++;
    }
    uint16_t value = 0U;
    uint8_t negative = 0U;
    if (*text == '-') {
        negative = 1U;
        text++;
    }
    while (*text >= '0' && *text <= '9') {
        value = (uint16_t)(value * 10U + (uint16_t)(*text - '0'));
        text++;
    }
    return negative ? (uint16_t)(0U - value) : value;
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
    uart_write("json ready\n");
    uart_write("send {\"temp\":25} then Enter\n");

    for (;;) {
        char line[64];
        if (read_line(line, 64U) == 0U) {
            HAL_Delay(100);
            continue;
        }
        const char *key = strstr(line, "\"temp\"");
        if (key == NULL) {
            uart_write("no temp key\n");
            continue;
        }
        const char *colon = strchr(key, ':');
        if (colon == NULL) {
            uart_write("parse fail\n");
            continue;
        }
        uint16_t temp = parse_int(colon + 1);
        uart_write("{\"temp\":");
        print_u16(temp);
        uart_write("}");
        uart_write("\n");
    }
}
