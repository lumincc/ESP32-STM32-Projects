#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static TIM_HandleTypeDef tim_handle;
static volatile uint32_t prev_capture;
static volatile uint32_t capture_count;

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

static void ic_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF1_TIM2;
    HAL_GPIO_Init(GPIOA, &gpio);

    tim_handle.Instance = TIM2;
    tim_handle.Init.Prescaler = 15U;
    tim_handle.Init.Period = 0xFFFFFFFFU;
    tim_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
    tim_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    HAL_TIM_IC_Init(&tim_handle);

    TIM_IC_InitTypeDef ic = {0};
    ic.ICPolarity = TIM_ICPOLARITY_RISING;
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
    if (tim->Instance != TIM2) {
        return;
    }
    uint32_t now = HAL_TIM_ReadCapturedValue(tim, TIM_CHANNEL_1);
    uint32_t period = now - prev_capture;
    prev_capture = now;
    capture_count++;

    char buf[32];
    buf[0] = 'p'; buf[1] = 'e'; buf[2] = 'r'; buf[3] = 'i'; buf[4] = 'o';
    buf[5] = 'd'; buf[6] = '='; buf[7] = '0'; buf[8] = '0'; buf[9] = '0';
    buf[10] = '0'; buf[11] = '0'; buf[12] = '0'; buf[13] = '0'; buf[14] = ' ';
    buf[15] = 'f'; buf[16] = 'r'; buf[17] = 'e'; buf[18] = 'q'; buf[19] = '=';
    buf[20] = '0'; buf[21] = '0'; buf[22] = '0'; buf[23] = '0'; buf[24] = '\n';
    uint32_t d = period;
    for (int i = 13; i >= 7; i--) { buf[i] = '0' + (d % 10U); d /= 10U; }
    uint32_t freq = (period > 0U) ? (1000000U / period) : 0U;
    d = freq;
    for (int i = 23; i >= 20; i--) { buf[i] = '0' + (d % 10U); d /= 10U; }
    HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 25U, HAL_MAX_DELAY);
}

int main(void)
{
    HAL_Init();
    uart_init();
    ic_init();
    uart_write("ready\n");

    for (;;) {
        HAL_Delay(100);
    }
}
