#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static SPI_HandleTypeDef spi_handle;
static TIM_HandleTypeDef tim_handle;
static DMA_HandleTypeDef dma_tx;
static volatile uint32_t refresh_pending;
static volatile uint32_t dma_done;

static uint8_t framebuffer[24 * 8 * 2];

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

static void spi_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF5_SPI1;
    gpio.Pin = GPIO_PIN_7;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_5;
    HAL_GPIO_Init(GPIOA, &gpio);

    gpio.Pin = GPIO_PIN_4;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_PULLDOWN;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);

    gpio.Pin = GPIO_PIN_3;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_3, GPIO_PIN_SET);

    spi_handle.Instance = SPI1;
    spi_handle.Init.Mode = SPI_MODE_MASTER;
    spi_handle.Init.Direction = SPI_DIRECTION_2LINES;
    spi_handle.Init.DataSize = SPI_DATASIZE_8BIT;
    spi_handle.Init.CLKPolarity = SPI_POLARITY_LOW;
    spi_handle.Init.CLKPhase = SPI_PHASE_1EDGE;
    spi_handle.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
    spi_handle.Init.FirstBit = SPI_FIRSTBIT_MSB;
    spi_handle.Init.TIMode = SPI_TIMODE_DISABLED;
    spi_handle.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLED;
    spi_handle.Init.NSS = SPI_NSS_SOFT;
    HAL_SPI_Init(&spi_handle);
}

static void timer_init(void)
{
    tim_handle.Instance = TIM2;
    tim_handle.Init.Prescaler = 83U;
    tim_handle.Init.Period = 9999U;
    tim_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
    tim_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    tim_handle.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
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
        refresh_pending = 1U;
    }
}

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)
{
    if (hspi->Instance == SPI1) {
        dma_done = 1U;
    }
}

static void send_byte(uint8_t value)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    HAL_SPI_Transmit(&spi_handle, &value, 1U, 100U);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
}

static void send_command(uint8_t command)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_3, GPIO_PIN_RESET);
    send_byte((uint8_t)(0xC0U | command));
}

static void send_data_byte(uint8_t value)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_3, GPIO_PIN_SET);
    send_byte((uint8_t)(0x40U | value));
}

static void refresh_framebuffer(void)
{
    send_command(0xE2U);
    send_command(0x00U);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_3, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    HAL_StatusTypeDef status = HAL_SPI_Transmit_DMA(&spi_handle, framebuffer, (uint16_t)sizeof(framebuffer));
    if (status != HAL_OK) {
        uint16_t i;
        for (i = 0U; i < (uint16_t)sizeof(framebuffer); i++) {
            send_byte((uint8_t)(0x40U | framebuffer[i]));
        }
    }
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
}

static void init_display(void)
{
    send_command(0x00U);
    send_command(0x20U);
    send_command(0x1FU);
    send_command(0x81U);
    send_command(0x3FU);
}

static void draw_test_pattern(void)
{
    uint16_t i;
    for (i = 0U; i < (uint16_t)sizeof(framebuffer); i++) {
        framebuffer[i] = (uint8_t)(i & 0xFFU);
    }
}

int main(void)
{
    HAL_Init();
    uart_init();
    spi_init();
    timer_init();
    draw_test_pattern();
    init_display();
    refresh_framebuffer();
    uart_write("uc1609 ready\n");

    for (;;) {
        if (refresh_pending) {
            refresh_pending = 0U;
            refresh_framebuffer();
        }
        HAL_Delay(10);
    }
}
