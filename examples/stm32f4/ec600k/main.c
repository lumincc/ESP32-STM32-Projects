#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart1_handle;
static UART_HandleTypeDef uart2_handle;

static void uart_write2(const char *text)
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
    uart2_handle.Init.BaudRate = 9600;
    uart2_handle.Init.WordLength = UART_WORDLENGTH_8B;
    uart2_handle.Init.StopBits = UART_STOPBITS_1;
    uart2_handle.Init.Parity = UART_PARITY_NONE;
    uart2_handle.Init.Mode = UART_MODE_TX_RX;
    uart2_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    HAL_UART_Init(&uart2_handle);
}

static void ec600k_write(const char *text)
{
    HAL_UART_Transmit(&uart1_handle, (uint8_t *)text, (uint16_t)strlen(text), HAL_MAX_DELAY);
}

static void ec600k_read_line(char *buf, uint16_t max_len)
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

static void xy_md02_query(void)
{
    uint8_t cmd[5] = {0x01U, 0x03U, 0x00U, 0x00U, 0x02U};
    HAL_UART_Transmit(&uart2_handle, cmd, 5U, HAL_MAX_DELAY);
    uint8_t resp[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    if (HAL_UART_Receive(&uart2_handle, resp, 9U, 500U) == HAL_OK) {
        uint16_t humidity = (uint16_t)((uint16_t)resp[3] << 8 | resp[4]);
        uint16_t temp = (uint16_t)((uint16_t)resp[5] << 8 | resp[6]);
        uart_write2("humidity=");
        char buf[6];
        buf[0] = (char)('0' + ((humidity / 10000U) % 10U));
        buf[1] = (char)('0' + ((humidity / 1000U) % 10U));
        buf[2] = (char)('0' + ((humidity / 100U) % 10U));
        buf[3] = (char)('0' + ((humidity / 10U) % 10U));
        buf[4] = (char)('0' + (humidity % 10U));
        buf[5] = '\n';
        HAL_UART_Transmit(&uart2_handle, (uint8_t *)buf, 6U, HAL_MAX_DELAY);
        uart_write2("temp=");
        buf[0] = (char)('0' + ((temp / 10000U) % 10U));
        buf[1] = (char)('0' + ((temp / 1000U) % 10U));
        buf[2] = (char)('0' + ((temp / 100U) % 10U));
        buf[3] = (char)('0' + ((temp / 10U) % 10U));
        buf[4] = (char)('0' + (temp % 10U));
        buf[5] = '\n';
        HAL_UART_Transmit(&uart2_handle, (uint8_t *)buf, 6U, HAL_MAX_DELAY);
    } else {
        uart_write2("xy fail\n");
    }
}

int main(void)
{
    HAL_Init();
    uart1_init();
    uart2_init();
    uart_write2("ec600k ready\n");

    ec600k_write("AT\r\n");
    char line[64];
    ec600k_read_line(line, 64U);
    uart_write2(line);

    ec600k_write("AT+CGATT=1\r\n");
    HAL_Delay(200);
    ec600k_write("AT+CGDCONT=1,\"IP\",\"CMNET\"\r\n");
    HAL_Delay(200);

    for (;;) {
        xy_md02_query();
        HAL_Delay(2000);
    }
}
