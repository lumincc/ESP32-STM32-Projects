#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static TIM_HandleTypeDef tim_handle;

static volatile uint32_t capture_count;
static volatile uint32_t capture_values[40];
static volatile uint32_t capture_ready;
static volatile uint32_t prev_capture;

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

static void dht22_gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF1_TIM2;
    HAL_GPIO_Init(GPIOA, &gpio);
}

static void timer_init(void)
{
    tim_handle.Instance = TIM2;
    tim_handle.Init.Prescaler = 83U;
    tim_handle.Init.Period = 0xFFFFFFFFU;
    tim_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
    tim_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    tim_handle.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    HAL_TIM_IC_Init(&tim_handle);

    TIM_IC_InitTypeDef ic = {0};
    ic.ICPolarity = TIM_ICPOLARITY_BOTHEDGE;
    ic.ICPrescaler = TIM_ICPSC_DIV1;
    ic.ICFilter = 0U;
    HAL_TIM_IC_ConfigChannel(&tim_handle, &ic, TIM_CHANNEL_1);
    HAL_TIM_IC_Start_IT(&tim_handle, TIM_CHANNEL_1);
    HAL_NVIC_SetPriority(TIM2_IRQn, 2U, 0U);
    HAL_NVIC_EnableIRQ(TIM2_IRQn);
}

void TIM2_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&tim_handle);
}

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *tim)
{
    uint32_t now = HAL_TIM_ReadCapturedValue(tim, TIM_CHANNEL_1);
    uint32_t delta = now - prev_capture;
    prev_capture = now;
    if (capture_count < 40U) {
        capture_values[capture_count] = delta;
        capture_count++;
    }
    if (capture_count >= 40U) {
        capture_ready = 1U;
    }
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

static void decode_frame(void)
{
    uint32_t i;
    uint8_t bits[40] = {0};
    for (i = 0U; i < 40U; i++) {
        bits[i] = (capture_values[i] > 40U) ? 1U : 0U;
    }
    uint8_t bytes[5] = {0, 0, 0, 0, 0};
    uint32_t j;
    for (j = 0U; j < 5U; j++) {
        uint32_t k;
        for (k = 0U; k < 8U; k++) {
            bytes[j] = (uint8_t)((bytes[j] << 1) | bits[(j * 8U) + k]);
        }
    }
    uint8_t checksum = (uint8_t)(bytes[0] + bytes[1] + bytes[2] + bytes[3]);
    if (checksum != bytes[4]) {
        uart_write("checksum fail\n");
        return;
    }
    uint16_t humidity = (uint16_t)((uint16_t)bytes[0] << 8 | bytes[1]);
    int16_t temp_x10 = (int16_t)((uint16_t)bytes[2] << 8 | bytes[3]);
    if (temp_x10 & 0x8000U) {
        temp_x10 = -(int16_t)(temp_x10 & 0x7FFFU);
    }
    uart_write("humidity=");
    print_u16(humidity);
    uart_write("temp_x10=");
    if (temp_x10 < 0) {
        uart_write("-");
        print_u16((uint16_t)(-temp_x10));
    } else {
        print_u16((uint16_t)temp_x10);
    }
}

static void start_read(void)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
    HAL_Delay(18);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
    capture_count = 0U;
    capture_ready = 0U;
    prev_capture = 0U;
}

int main(void)
{
    HAL_Init();
    uart_init();
    dht22_gpio_init();
    timer_init();
    uart_write("dht22 ready\n");

    for (;;) {
        start_read();
        uint32_t waited = 0U;
        while (!capture_ready && waited < 100U) {
            HAL_Delay(10);
            waited++;
        }
        if (capture_ready) {
            decode_frame();
        } else {
            uart_write("timeout\n");
        }
        HAL_Delay(2000);
    }
}
