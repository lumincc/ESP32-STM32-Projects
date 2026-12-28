#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static TIM_HandleTypeDef tim_handle;
static volatile uint32_t tick_count;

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
    tim_handle.Instance = TIM2;
    tim_handle.Init.Prescaler = 15U;
    tim_handle.Init.Period = 999999U;
    tim_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
    tim_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    HAL_TIM_Base_Init(&tim_handle);
    HAL_TIM_Base_Start_IT(&tim_handle);
    HAL_NVIC_SetPriority(TIM2_IRQn, 2U, 0U);
    HAL_NVIC_EnableIRQ(TIM2_IRQn);
}

void TIM2_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&tim_handle);
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *tim)
{
    if (tim->Instance == TIM2) {
        tick_count++;
        char buf[10];
        buf[0] = 't'; buf[1] = 'i'; buf[2] = 'c'; buf[3] = 'k'; buf[4] = '='; buf[5] = '0';
        buf[6] = '0'; buf[7] = '0'; buf[8] = '0'; buf[9] = '\n';
        uint32_t d = tick_count;
        for (int i = 8; i >= 5; i--) { buf[i] = '0' + (d % 10U); d /= 10U; }
        HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 10U, HAL_MAX_DELAY);
    }
}

int main(void)
{
    HAL_Init();
    uart_init();
    tim_init();
    uart_write("ready\n");

    for (;;) {
        HAL_Delay(100);
    }
}
