#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static TIM_HandleTypeDef tim_handle;

static volatile uint32_t rising_capture;
static volatile uint32_t falling_capture;
static volatile uint32_t pulse_done;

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

static void trigger_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_1;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
}

static void echo_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF1_TIM2;
    HAL_GPIO_Init(GPIOA, &gpio);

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
    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET) {
        rising_capture = now;
    } else {
        falling_capture = now;
        pulse_done = 1U;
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

static void trigger_pulse(void)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_SET);
    HAL_Delay(10);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
    pulse_done = 0U;
    rising_capture = 0U;
    falling_capture = 0U;
}

int main(void)
{
    HAL_Init();
    uart_init();
    trigger_init();
    echo_init();
    uart_write("hcsr04 ready\n");

    for (;;) {
        trigger_pulse();
        uint32_t waited = 0U;
        while (!pulse_done && waited < 50U) {
            HAL_Delay(10);
            waited++;
        }
        if (pulse_done && falling_capture > rising_capture) {
            uint32_t duration_us = falling_capture - rising_capture;
            uint16_t distance_mm = (uint16_t)((duration_us * 343U) / 2000U);
            uart_write("dist_mm=");
            print_u16(distance_mm);
        } else {
            uart_write("no echo\n");
        }
        HAL_Delay(500);
    }
}
