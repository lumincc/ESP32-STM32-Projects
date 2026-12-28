#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static TIM_HandleTypeDef tim1_handle;
static TIM_HandleTypeDef tim2_handle;

typedef struct {
    float kp;
    float ki;
    float kd;
    float integral;
    float prev_error;
    float output_min;
    float output_max;
} pid_t;

static float pid_update(pid_t *pid, float setpoint, float measurement)
{
    float error = setpoint - measurement;
    pid->integral += error;
    float derivative = error - pid->prev_error;
    pid->prev_error = error;
    float out = pid->kp * error + pid->ki * pid->integral + pid->kd * derivative;
    if (out > pid->output_max) {
        out = pid->output_max;
    }
    if (out < pid->output_min) {
        out = pid->output_min;
    }
    return out;
}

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

static void pwm_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF1_TIM1;
    gpio.Pin = GPIO_PIN_8;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_9;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_10;
    HAL_GPIO_Init(GPIOA, &gpio);

    tim1_handle.Instance = TIM1;
    tim1_handle.Init.Prescaler = 83U;
    tim1_handle.Init.Period = 4999U;
    tim1_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
    tim1_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    tim1_handle.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    HAL_TIM_PWM_Init(&tim1_handle);

    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode = TIM_OCMODE_PWM1;
    oc.Pulse = 2500U;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCIdleState = TIM_OCIDLESTATE_RESET;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    HAL_TIM_PWM_ConfigChannel(&tim1_handle, &oc, TIM_CHANNEL_1);
    HAL_TIM_PWM_ConfigChannel(&tim1_handle, &oc, TIM_CHANNEL_2);
    HAL_TIM_PWM_ConfigChannel(&tim1_handle, &oc, TIM_CHANNEL_3);
    HAL_TIM_PWM_Start(&tim1_handle, TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(&tim1_handle, TIM_CHANNEL_2);
    HAL_TIM_PWM_Start(&tim1_handle, TIM_CHANNEL_3);
}

static void hall_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_NOPULL;
    gpio.Pin = GPIO_PIN_0;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_1;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_2;
    HAL_GPIO_Init(GPIOA, &gpio);

    tim2_handle.Instance = TIM2;
    tim2_handle.Init.Prescaler = 83U;
    tim2_handle.Init.Period = 9999U;
    tim2_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
    tim2_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    tim2_handle.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    HAL_TIM_Base_Init(&tim2_handle);
    HAL_TIM_Base_Start_IT(&tim2_handle);
    HAL_NVIC_SetPriority(TIM2_IRQn, 2U, 0U);
    HAL_NVIC_EnableIRQ(TIM2_IRQn);
}

void TIM2_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&tim2_handle);
}

static uint32_t hall_sector(void)
{
    uint32_t a = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) ? 1U : 0U;
    uint32_t b = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_1) ? 1U : 0U;
    uint32_t c = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_2) ? 1U : 0U;
    return (a << 2) | (b << 1) | c;
}

static void set_pwm(uint16_t duty)
{
    __IO uint32_t *ccr1 = &tim1_handle.Instance->CCR1;
    __IO uint32_t *ccr2 = &tim1_handle.Instance->CCR2;
    __IO uint32_t *ccr3 = &tim1_handle.Instance->CCR3;
    *ccr1 = duty;
    *ccr2 = (uint16_t)(5000U - duty);
    *ccr3 = duty / 2U;
}

int main(void)
{
    HAL_Init();
    uart_init();
    pwm_init();
    hall_init();
    uart_write("foc ready\n");

    pid_t speed_pid = {1.0f, 0.05f, 0.01f, 0.0f, 0.0f, 0.0f, 5000.0f};
    pid_t current_pid = {0.5f, 0.02f, 0.0f, 0.0f, 0.0f, -1000.0f, 1000.0f};
    pid_t angle_pid = {1.0f, 0.0f, 0.05f, 0.0f, 0.0f, -3.0f, 3.0f};

    uint32_t count = 0U;
    while (count < 100U) {
        uint32_t sector = hall_sector();
        float measured = (float)(sector * 10U);
        float speed_out = pid_update(&speed_pid, 100.0f, measured);
        float current_out = pid_update(&current_pid, speed_out, measured);
        float angle_out = pid_update(&angle_pid, current_out, (float)sector);
        uint16_t duty = (uint16_t)(2500.0f + angle_out * 100.0f);
        if (duty > 5000U) {
            duty = 5000U;
        }
        set_pwm(duty);
        count++;
        HAL_Delay(10);
    }
    uart_write("foc done\n");

    for (;;) {
        HAL_Delay(100);
    }
}
