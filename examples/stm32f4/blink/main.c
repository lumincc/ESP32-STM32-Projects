#include "stm32f4xx_hal.h"

/* Skeleton only. Not built: arm-none-eabi-gcc and STM32Cube/HAL were not found
 * locally. See docs/decisions/lane-stm32.md. */

static void clock_init(void)
{
    HAL_Init();
}

static void led_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_5;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &gpio);
}

int main(void)
{
    clock_init();
    led_init();

    for (;;) {
        HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
        HAL_Delay(500);
    }
}
