#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static TIM_HandleTypeDef tim_handle;
static uint32_t duty_pct;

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

static void motor_gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Pin = GPIO_PIN_11 | GPIO_PIN_12;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11 | GPIO_PIN_12, GPIO_PIN_RESET);
}

static void pwm_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_5;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF1_TIM2;
    HAL_GPIO_Init(GPIOA, &gpio);

    tim_handle.Instance = TIM2;
    tim_handle.Init.Prescaler = 83U;      /* 84 MHz / 84 = 1 MHz */
    tim_handle.Init.Period = 99U;        /* 10 kHz */
    tim_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
    tim_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    HAL_TIM_PWM_Init(&tim_handle);

    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode = TIM_OCMODE_PWM1;
    oc.Pulse = 0U;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    HAL_TIM_PWM_ConfigChannel(&tim_handle, &oc, TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(&tim_handle, TIM_CHANNEL_1);
}

static void set_duty(uint32_t pct)
{
    duty_pct = pct % 101U;
    __HAL_TIM_SET_COMPARE(&tim_handle, TIM_CHANNEL_1, (duty_pct * 100U) / 100U);
}

static void set_direction(uint8_t forward)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, forward ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, forward ? GPIO_PIN_RESET : GPIO_PIN_SET);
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
    motor_gpio_init();
    pwm_init();
    uart_write("l293d-motor ready\n");

    uint32_t level = 0U;
    for (;;) {
        set_direction(1U);
        set_duty(level);
        uart_write("forward duty_pct=");
        print_u16((uint16_t)duty_pct);
        HAL_Delay(1000);
        set_direction(0U);
        set_duty(level);
        uart_write("reverse duty_pct=");
        print_u16((uint16_t)duty_pct);
        HAL_Delay(1000);
        level = (level + 25U) % 101U;
    }
}
