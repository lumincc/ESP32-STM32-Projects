#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static EXTI_HandleTypeDef exti_handle;
static volatile uint32_t rising_count;
static volatile uint32_t falling_count;
static volatile uint32_t last_edge_tick;

static void exti_pending_callback(void);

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

static void button_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOA, &gpio);

    EXTI_ConfigTypeDef exti = {0};
    exti.Line = EXTI_LINE_0;
    exti.Mode = EXTI_MODE_INTERRUPT;
    exti.Trigger = EXTI_TRIGGER_RISING_FALLING;
    exti.GPIOSel = EXTI_GPIOA;
    HAL_EXTI_GetHandle(&exti_handle, EXTI_LINE_0);
    HAL_EXTI_SetConfigLine(&exti_handle, &exti);
    HAL_EXTI_RegisterCallback(&exti_handle, HAL_EXTI_COMMON_CB_ID, exti_pending_callback);
    HAL_NVIC_SetPriority(EXTI0_IRQn, 2U, 0U);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);
    last_edge_tick = HAL_GetTick();
}

void EXTI0_IRQHandler(void)
{
    HAL_EXTI_IRQHandler(&exti_handle);
}

static void exti_pending_callback(void)
{
    uint32_t now = HAL_GetTick();
    if ((now - last_edge_tick) < 20U) {
        return;
    }
    last_edge_tick = now;
    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET) {
        rising_count++;
        uart_write("rising=");
    } else {
        falling_count++;
        uart_write("falling=");
    }
    print_u32(rising_count + falling_count);
    uart_write("rising_total=");
    print_u32(rising_count);
    uart_write("falling_total=");
    print_u32(falling_count);
}

int main(void)
{
    HAL_Init();
    uart_init();
    button_init();
    uart_write("gpio-interrupt-both ready\n");

    for (;;) {
        HAL_Delay(100);
    }
}
