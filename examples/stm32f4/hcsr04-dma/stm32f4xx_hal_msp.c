#include "stm32f4xx_hal.h"

static DMA_HandleTypeDef dma_sample;

void HAL_MspInit(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();
}

void HAL_UART_MspInit(UART_HandleTypeDef *uart)
{
    if (uart->Instance == USART2) {
        __HAL_RCC_USART2_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();
    }
}

void HAL_TIM_MspInit(TIM_HandleTypeDef *tim)
{
    if (tim->Instance == TIM2) {
        __HAL_RCC_TIM2_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();

        /* DMA1 Stream2, channel 5 (TIM2 CH1), circular ring
         * buffer for pulse-duration samples. */
        dma_sample.Instance = DMA1_Stream2;
        dma_sample.Init.Channel = DMA_CHANNEL_5;
        dma_sample.Init.Direction = DMA_PERIPH_TO_MEMORY;
        dma_sample.Init.PeriphInc = DMA_PINC_DISABLE;
        dma_sample.Init.MemInc = DMA_MINC_ENABLE;
        dma_sample.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
        dma_sample.Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
        dma_sample.Init.Mode = DMA_CIRCULAR;
        dma_sample.Init.Priority = DMA_PRIORITY_HIGH;
        dma_sample.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
        dma_sample.Init.FIFOThreshold = DMA_FIFO_THRESHOLD_FULL;
        dma_sample.Init.MemBurst = DMA_MBURST_SINGLE;
        dma_sample.Init.PeriphBurst = DMA_PBURST_SINGLE;
        HAL_DMA_Init(&dma_sample);
        tim->hdma[TIM_DMA_ID_CC1] = &dma_sample;
    }
}
