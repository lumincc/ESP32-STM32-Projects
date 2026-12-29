#include "stm32f4xx_hal.h"

static DMA_HandleTypeDef dma_tx;
static DMA_HandleTypeDef dma_rx;

void HAL_MspInit(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_DMA2_CLK_ENABLE();
}

void HAL_UART_MspInit(UART_HandleTypeDef *uart)
{
    if (uart->Instance == USART1) {
        __HAL_RCC_USART1_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();

        dma_tx.Instance = DMA2_Stream7;
        dma_tx.Init.Channel = DMA_CHANNEL_4;
        dma_tx.Init.Direction = DMA_MEMORY_TO_PERIPH;
        dma_tx.Init.PeriphInc = DMA_PINC_DISABLE;
        dma_tx.Init.MemInc = DMA_MINC_ENABLE;
        dma_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
        dma_tx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
        dma_tx.Init.Mode = DMA_NORMAL;
        dma_tx.Init.Priority = DMA_PRIORITY_HIGH;
        dma_tx.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
        dma_tx.Init.FIFOThreshold = DMA_FIFO_THRESHOLD_FULL;
        dma_tx.Init.MemBurst = DMA_MBURST_SINGLE;
        dma_tx.Init.PeriphBurst = DMA_PBURST_SINGLE;
        HAL_DMA_Init(&dma_tx);
        uart->hdmatx = &dma_tx;
        HAL_NVIC_SetPriority(DMA2_Stream7_IRQn, 2U, 0U);
        HAL_NVIC_EnableIRQ(DMA2_Stream7_IRQn);

        dma_rx.Instance = DMA2_Stream5;
        dma_rx.Init.Channel = DMA_CHANNEL_4;
        dma_rx.Init.Direction = DMA_PERIPH_TO_MEMORY;
        dma_rx.Init.PeriphInc = DMA_PINC_DISABLE;
        dma_rx.Init.MemInc = DMA_MINC_ENABLE;
        dma_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
        dma_rx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
        dma_rx.Init.Mode = DMA_NORMAL;
        dma_rx.Init.Priority = DMA_PRIORITY_HIGH;
        dma_rx.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
        dma_rx.Init.FIFOThreshold = DMA_FIFO_THRESHOLD_FULL;
        dma_rx.Init.MemBurst = DMA_MBURST_SINGLE;
        dma_rx.Init.PeriphBurst = DMA_PBURST_SINGLE;
        HAL_DMA_Init(&dma_rx);
        uart->hdmarx = &dma_rx;
        HAL_NVIC_SetPriority(DMA2_Stream5_IRQn, 2U, 0U);
        HAL_NVIC_EnableIRQ(DMA2_Stream5_IRQn);
    }
}
