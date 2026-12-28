#include "stm32f4xx_hal.h"

void HAL_MspInit(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
}

void HAL_TIM_MspPostInit(TIM_HandleTypeDef *tim)
{
    if (tim->Instance == TIM2) {
        __HAL_RCC_TIM2_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();
    }
}
