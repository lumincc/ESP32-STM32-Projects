#include "stm32f4xx_hal.h"
#include <string.h>

#define SDS011_FRAME_LEN 10U

static UART_HandleTypeDef uart_handle;
static volatile uint8_t rx_byte;
static uint8_t frame[SDS011_FRAME_LEN];
static uint8_t frame_index;
static uint8_t frame_ready;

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
    uart_handle.Init.BaudRate = 9600;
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

/* SDS011 data frame: AA C0 pm25_lo pm25_hi pm10_lo pm10_hi
 * 00 00 checksum EB. Concentrations are little-endian
 * values in 0.1 ug/m3 units. */
static uint8_t frame_checksum_ok(const uint8_t *f)
{
    uint8_t sum = 0U;
    uint8_t i;
    for (i = 1U; i < 7U; i++) {
        sum = (uint8_t)(sum + f[i]);
    }
    return sum == f[7];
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

static void process_frame(void)
{
    if ((frame[0] != 0xAAU) || (frame[1] != 0xC0U) || (frame[9] != 0xEBU) ||
        !frame_checksum_ok(frame)) {
        uart_write("bad frame\n");
        return;
    }
    uint16_t pm25_x10 = (uint16_t)((uint16_t)frame[3] << 8 | frame[2]);
    uint16_t pm10_x10 = (uint16_t)((uint16_t)frame[5] << 8 | frame[4]);
    uart_write("pm25_x10=");
    print_u16(pm25_x10);
    uart_write("pm10_x10=");
    print_u16(pm10_x10);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart->Instance != USART1) {
        return;
    }
    if (frame_index == 0U && rx_byte != 0xAAU) {
        HAL_UART_Receive_IT(&uart_handle, (uint8_t *)&rx_byte, 1U);
        return;
    }
    frame[frame_index] = rx_byte;
    frame_index++;
    if (frame_index >= SDS011_FRAME_LEN) {
        frame_index = 0U;
        frame_ready = 1U;
    }
    HAL_UART_Receive_IT(&uart_handle, (uint8_t *)&rx_byte, 1U);
}

int main(void)
{
    HAL_Init();
    uart_init();
    uart_write("sds011 ready\n");

    for (;;) {
        if (frame_ready) {
            frame_ready = 0U;
            process_frame();
        }
        HAL_Delay(10);
    }
}
