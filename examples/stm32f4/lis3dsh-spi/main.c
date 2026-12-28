#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static SPI_HandleTypeDef spi_handle;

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
    gpio.Pin = GPIO_PIN_6;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_5;
    HAL_GPIO_Init(GPIOA, &gpio);

    gpio.Pin = GPIO_PIN_3;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOE, &gpio);
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_SET);

    spi_handle.Instance = SPI1;
    spi_handle.Init.Mode = SPI_MODE_MASTER;
    spi_handle.Init.Direction = SPI_DIRECTION_2LINES;
    spi_handle.Init.DataSize = SPI_DATASIZE_8BIT;
    spi_handle.Init.CLKPolarity = SPI_POLARITY_LOW;
    spi_handle.Init.CLKPhase = SPI_PHASE_1EDGE;
    spi_handle.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
    spi_handle.Init.FirstBit = SPI_FIRSTBIT_MSB;
    spi_handle.Init.TIMode = SPI_TIMODE_DISABLED;
    spi_handle.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLED;
    spi_handle.Init.NSS = SPI_NSS_SOFT;
    HAL_SPI_Init(&spi_handle);
}

static HAL_StatusTypeDef lis3dsh_write(uint8_t reg, uint8_t value)
{
    uint8_t tx[2] = {reg, value};
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_RESET);
    HAL_StatusTypeDef status = HAL_SPI_Transmit(&spi_handle, tx, 2U, 100U);
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_SET);
    return status;
}

static HAL_StatusTypeDef lis3dsh_read(uint8_t reg, uint8_t *buf, uint16_t len)
{
    uint8_t tx[2] = {(uint8_t)(reg | 0x80U), 0x00U};
    uint8_t rx[2] = {0, 0};
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_RESET);
    HAL_StatusTypeDef status = HAL_SPI_TransmitReceive(&spi_handle, tx, rx, 2U, 100U);
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_SET);
    if (status != HAL_OK || len == 0U) {
        return status;
    }
    buf[0] = rx[1];
    return HAL_OK;
}

static int16_t read_axis(uint8_t low_reg, uint8_t high_reg)
{
    uint8_t low = 0U;
    uint8_t high = 0U;
    if (lis3dsh_read(low_reg, &low, 1U) != HAL_OK) {
        return 0;
    }
    if (lis3dsh_read(high_reg, &high, 1U) != HAL_OK) {
        return 0;
    }
    return (int16_t)((uint16_t)high << 8 | low);
}

int main(void)
{
    HAL_Init();
    uart_init();
    spi_init();
    uart_write("lis3dsh start\n");

    uint8_t whoami = 0U;
    if (lis3dsh_read(0x0FU, &whoami, 1U) != HAL_OK) {
        uart_write("no device\n");
    } else {
        char buf[12];
        buf[0] = 'w'; buf[1] = 'h'; buf[2] = 'o'; buf[3] = 'a';
        buf[4] = 'm'; buf[5] = 'i'; buf[6] = '='; buf[7] = '0'; buf[8] = 'x';
        const char *hex = "0123456789ABCDEF";
        buf[9] = hex[(whoami >> 4) & 0xFU];
        buf[10] = hex[whoami & 0xFU];
        HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 11U, HAL_MAX_DELAY);
        uart_write("\n");
        lis3dsh_write(0x1EU, 0x50U);
        int16_t x = read_axis(0x08U, 0x09U);
        int16_t y = read_axis(0x0AU, 0x0BU);
        int16_t z = read_axis(0x0CU, 0x0DU);
        char line[28];
        line[0] = 'x'; line[1] = '='; line[2] = '0'; line[3] = '0';
        line[4] = '0'; line[5] = '0'; line[6] = ' '; line[7] = 'y';
        line[8] = '='; line[9] = '0'; line[10] = '0'; line[11] = '0';
        line[12] = '0'; line[13] = ' '; line[14] = 'z'; line[15] = '=';
        line[16] = '0'; line[17] = '0'; line[18] = '0'; line[19] = '0';
        line[20] = '\n';
        uint32_t d = (uint32_t)(x < 0 ? -x : x);
        for (int i = 5; i >= 2; i--) { line[i] = '0' + (d % 10U); d /= 10U; }
        d = (uint32_t)(y < 0 ? -y : y);
        for (int i = 12; i >= 9; i--) { line[i] = '0' + (d % 10U); d /= 10U; }
        d = (uint32_t)(z < 0 ? -z : z);
        for (int i = 19; i >= 16; i--) { line[i] = '0' + (d % 10U); d /= 10U; }
        HAL_UART_Transmit(&uart_handle, (uint8_t *)line, 21U, HAL_MAX_DELAY);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, (z > 0) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }

    for (;;) {
        HAL_Delay(100);
    }
}
