#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static TIM_HandleTypeDef tim_handle;
static volatile uint32_t interrupt_count;
static volatile uint32_t start_tick;
static volatile uint32_t last_report_tick;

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

static void tim_init(void)
{
    /* TIM3: 84 MHz / 84 = 1 MHz tick, period 999 => 1 ms interrupt. */
    tim_handle.Instance = TIM3;
    tim_handle.Init.Prescaler = 83U;
    tim_handle.Init.Period = 999U;
    tim_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
    tim_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    HAL_TIM_Base_Init(&tim_handle);
    HAL_TIM_Base_Start_IT(&tim_handle);
    HAL_NVIC_SetPriority(TIM3_IRQn, 2U, 0U);
    HAL_NVIC_EnableIRQ(TIM3_IRQn);
    start_tick = HAL_GetTick();
    last_report_tick = start_tick;
}

void TIM3_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&tim_handle);
}

static void print_u32(uint32_t v)
{
    char buf[8];
    buf[0] = (char)('0' + ((v / 100000U) % 10U));
    buf[1] = (char)('0' + ((v / 10000U) % 10U));
    buf[2] = (char)('0' + ((v / 1000U) % 10U));
    buf[3] = (char)('0' + ((v / 100U) % 10U));
    buf[4] = (char)('0' + ((v / 10U) % 10U));
    buf[5] = (char)('0' + (v % 10U));
    buf[6] = '\n';
    HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 7U, HAL_MAX_DELAY);
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *tim)
{
    if (tim->Instance != TIM3) {
        return;
    }
    interrupt_count++;
    if ((interrupt_count % 100U) == 0U) {
        uint32_t now = HAL_GetTick();
        uart_write("period_ms=1 interrupts=");
        print_u32(interrupt_count);
        uart_write("report_delta_ms=");
        print_u32(now - last_report_tick);
        uart_write("elapsed_ms=");
        print_u32(now - start_tick);
        last_report_tick = now;
    }
}

int main(void)
{
    HAL_Init();
    uart_init();
    tim_init();
    uart_write("tim-it ready\n");

    for (;;) {
        HAL_Delay(100);
    }
}
