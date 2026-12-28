#include "stm32f4xx_hal.h"
#include "ff.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static SPI_HandleTypeDef spi1_handle;
static SPI_HandleTypeDef spi2_handle;

extern void diskio_set_spi(SPI_HandleTypeDef *spi, GPIO_TypeDef *port, uint16_t pin);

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

static void spi1_init(void)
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

    gpio.Pin = GPIO_PIN_9;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_9, GPIO_PIN_SET);

    gpio.Pin = GPIO_PIN_7;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOC, &gpio);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_7, GPIO_PIN_SET);

    gpio.Pin = GPIO_PIN_6;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOB, &gpio);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_SET);

    spi1_handle.Instance = SPI1;
    spi1_handle.Init.Mode = SPI_MODE_MASTER;
    spi1_handle.Init.Direction = SPI_DIRECTION_2LINES;
    spi1_handle.Init.DataSize = SPI_DATASIZE_8BIT;
    spi1_handle.Init.CLKPolarity = SPI_POLARITY_LOW;
    spi1_handle.Init.CLKPhase = SPI_PHASE_1EDGE;
    spi1_handle.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
    spi1_handle.Init.FirstBit = SPI_FIRSTBIT_MSB;
    spi1_handle.Init.TIMode = SPI_TIMODE_DISABLED;
    spi1_handle.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLED;
    spi1_handle.Init.NSS = SPI_NSS_SOFT;
    HAL_SPI_Init(&spi1_handle);
}

static void spi2_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF5_SPI2;
    gpio.Pin = GPIO_PIN_13;
    HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = GPIO_PIN_15;
    HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = GPIO_PIN_14;
    HAL_GPIO_Init(GPIOB, &gpio);

    gpio.Pin = GPIO_PIN_1;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOB, &gpio);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_SET);

    spi2_handle.Instance = SPI2;
    spi2_handle.Init.Mode = SPI_MODE_MASTER;
    spi2_handle.Init.Direction = SPI_DIRECTION_2LINES;
    spi2_handle.Init.DataSize = SPI_DATASIZE_8BIT;
    spi2_handle.Init.CLKPolarity = SPI_POLARITY_LOW;
    spi2_handle.Init.CLKPhase = SPI_PHASE_1EDGE;
    spi2_handle.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
    spi2_handle.Init.FirstBit = SPI_FIRSTBIT_MSB;
    spi2_handle.Init.TIMode = SPI_TIMODE_DISABLED;
    spi2_handle.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLED;
    spi2_handle.Init.NSS = SPI_NSS_SOFT;
    HAL_SPI_Init(&spi2_handle);
}

static void lcd_cmd(uint8_t command)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_9, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_RESET);
    HAL_SPI_Transmit(&spi1_handle, &command, 1U, 100U);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_SET);
}

static void lcd_data(const uint8_t *data, uint16_t len)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_9, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_RESET);
    HAL_SPI_Transmit(&spi1_handle, data, len, 100U);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_SET);
}

static void lcd_init(void)
{
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_7, GPIO_PIN_RESET);
    HAL_Delay(100);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_7, GPIO_PIN_SET);
    HAL_Delay(100);
    lcd_cmd(0x11U);
    lcd_cmd(0xD0U);
    {
        uint8_t d[2] = {0x00U, 0x20U};
        lcd_data(d, 2U);
    }
    lcd_cmd(0xCB);
    {
        uint8_t d[1] = {0x3DU};
        lcd_data(d, 1U);
    }
    lcd_cmd(0x2AU);
    {
        uint8_t d[4] = {0x00U, 0x00U, 0x00U, 0x7FU};
        lcd_data(d, 4U);
    }
    lcd_cmd(0x2BU);
    {
        uint8_t d[4] = {0x00U, 0x00U, 0x00U, 0x7FU};
        lcd_data(d, 4U);
    }
    lcd_cmd(0x3AU);
    {
        uint8_t d[1] = {0x55U};
        lcd_data(d, 1U);
    }
    lcd_cmd(0x29U);
}

static void lcd_clear(void)
{
    static uint8_t zeros[64 * 32] = {0};
    lcd_cmd(0x2CU);
    lcd_data(zeros, (uint16_t)sizeof(zeros));
}

static void lcd_play_frames(FIL *file)
{
    uint8_t frame[64 * 128];
    uint32_t frame_idx = 0U;
    while (f_read(file, frame, (UINT)sizeof(frame), NULL) == FR_OK) {
        lcd_cmd(0x2CU);
        lcd_data(frame, (uint16_t)sizeof(frame));
        frame_idx++;
        HAL_Delay(40);
    }
    uart_write("frames done\n");
    (void)frame_idx;
}

int main(void)
{
    HAL_Init();
    uart_init();
    spi1_init();
    spi2_init();
    lcd_init();
    lcd_clear();
    uart_write("st7789 ready\n");

    diskio_set_spi(&spi2_handle, GPIOB, GPIO_PIN_1);
    FATFS fs;
    if (f_mount(&fs, "SD", 1U) != FR_OK) {
        uart_write("mount fail\n");
        for (;;) {
            HAL_Delay(100);
        }
    }
    uart_write("mounted\n");

    FIL file;
    if (f_open(&file, "VIDEO.BIN", FA_READ) != FR_OK) {
        uart_write("no video\n");
        for (;;) {
            HAL_Delay(100);
        }
    }
    uart_write("playing\n");
    lcd_play_frames(&file);
    f_close(&file);

    for (;;) {
        HAL_Delay(100);
    }
}
