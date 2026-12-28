#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static TIM_HandleTypeDef tim_handle;
static volatile uint32_t step_count;
static volatile uint8_t phase;
static volatile uint8_t direction; /* 1 = forward, 0 = reverse */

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

static void coils_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1;
    HAL_GPIO_Init(GPIOB, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0 | GPIO_PIN_1, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0 | GPIO_PIN_1, GPIO_PIN_RESET);
}

static void timer_init(void)
{
    tim_handle.Instance = TIM2;
    tim_handle.Init.Prescaler = 83U;      /* 84 MHz / 84 = 1 MHz */
    tim_handle.Init.Period = 9999U;      /* ~100 Hz update */
    tim_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
    tim_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    HAL_TIM_Base_Init(&tim_handle);
    HAL_TIM_Base_Start_IT(&tim_handle);
    HAL_NVIC_SetPriority(TIM2_IRQn, 2U, 0U);
    HAL_NVIC_EnableIRQ(TIM2_IRQn);
}

static void apply_phase(uint8_t p)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, (p & 1U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, (p & 2U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, (p & 4U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, (p & 8U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void TIM2_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&tim_handle);
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *tim)
{
    if (tim->Instance != TIM2) {
        return;
    }
    if (direction) {
        phase = (uint8_t)((phase + 1U) & 3U);
    } else {
        phase = (uint8_t)((phase + 3U) & 3U);
    }
    apply_phase((uint8_t)(1U << phase));
    step_count++;
    if ((step_count % 200U) == 0U) {
        direction = (uint8_t)!direction;
    }
}

int main(void)
{
    HAL_Init();
    uart_init();
    coils_init();
    timer_init();
    uart_write("stepper ready\n");

    for (;;) {
        char buf[8];
        uint32_t v = step_count;
        buf[0] = (char)('0' + ((v / 100000U) % 10U));
        buf[1] = (char)('0' + ((v / 10000U) % 10U));
        buf[2] = (char)('0' + ((v / 1000U) % 10U));
        buf[3] = (char)('0' + ((v / 100U) % 10U));
        buf[4] = (char)('0' + ((v / 10U) % 10U));
        buf[5] = (char)('0' + (v % 10U));
        buf[6] = '\n';
        buf[7] = '\0';
        uart_write("steps=");
        HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 7U, HAL_MAX_DELAY);
        HAL_Delay(500);
    }
}
