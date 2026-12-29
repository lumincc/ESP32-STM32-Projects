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

static void oled_gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    /* D7 PA0, D6 PA1, D5 PA4 */
    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_4;
    HAL_GPIO_Init(GPIOA, &gpio);
    /* D4 PB0 */
    gpio.Pin = GPIO_PIN_0;
    HAL_GPIO_Init(GPIOB, &gpio);
    /* RS PC0, E PC1 */
    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1;
    HAL_GPIO_Init(GPIOC, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_4, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_0 | GPIO_PIN_1, GPIO_PIN_RESET);
}

static void oled_nibble(uint8_t nibble, uint8_t rs)
{
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_0, rs ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, (nibble & 0x08U) ? GPIO_PIN_SET : GPIO_PIN_RESET); /* D7 */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, (nibble & 0x04U) ? GPIO_PIN_SET : GPIO_PIN_RESET); /* D6 */
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, (nibble & 0x02U) ? GPIO_PIN_SET : GPIO_PIN_RESET); /* D5 */
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, (nibble & 0x01U) ? GPIO_PIN_SET : GPIO_PIN_RESET); /* D4 */
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, GPIO_PIN_SET);
    HAL_Delay(1);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, GPIO_PIN_RESET);
    HAL_Delay(1);
}

static void oled_byte(uint8_t value, uint8_t rs)
{
    oled_nibble((uint8_t)(value >> 4), rs);
    oled_nibble((uint8_t)(value & 0x0FU), rs);
}

static void oled_command(uint8_t command)
{
    oled_byte(command, 0U);
    HAL_Delay(2);
}

static void oled_char(char c)
{
    oled_byte((uint8_t)c, 1U);
}

static void oled_string(const char *text)
{
    while (*text != '\0') {
        oled_char(*text);
        text++;
    }
}

static void oled_init(void)
{
    HAL_Delay(40);
    oled_nibble(0x03U, 0U);
    HAL_Delay(5);
    oled_nibble(0x03U, 0U);
    HAL_Delay(5);
    oled_nibble(0x03U, 0U);
    HAL_Delay(5);
    oled_nibble(0x02U, 0U);
    HAL_Delay(5);
    oled_command(0x28U); /* 4-bit, 2 lines, 5x7 */
    oled_command(0x0CU); /* display on, cursor off */
    oled_command(0x06U); /* entry mode: increment, no shift */
    oled_command(0x01U); /* clear display */
    HAL_Delay(5);
}

int main(void)
{
    HAL_Init();
    uart_init();
    oled_gpio_init();
    oled_init();
    oled_command(0x80U); /* line 1 start */
    oled_string("WS0010 OLED!");
    oled_command(0xC0U); /* line 2 start */
    oled_string("16x2 4-bit OK");
    uart_write("ws0010 ready\n");

    for (;;) {
        HAL_Delay(100);
    }
}
