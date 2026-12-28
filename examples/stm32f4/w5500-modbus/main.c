#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef debug_handle; /* USART1 PA9/PA10 */
static UART_HandleTypeDef modbus_handle; /* USART2 PA2/PA3 */
static SPI_HandleTypeDef spi_handle; /* SPI1 PA5/PA6/PA7 */

static void debug_write(const char *text)
{
    HAL_UART_Transmit(&debug_handle, (uint8_t *)text, (uint16_t)strlen(text), HAL_MAX_DELAY);
}

static void debug_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART1;
    gpio.Pin = GPIO_PIN_9;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_10;
    HAL_GPIO_Init(GPIOA, &gpio);

    debug_handle.Instance = USART1;
    debug_handle.Init.BaudRate = 115200;
    debug_handle.Init.WordLength = UART_WORDLENGTH_8B;
    debug_handle.Init.StopBits = UART_STOPBITS_1;
    debug_handle.Init.Parity = UART_PARITY_NONE;
    debug_handle.Init.Mode = UART_MODE_TX_RX;
    debug_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    HAL_UART_Init(&debug_handle);
}

static void modbus_init(void)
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

    modbus_handle.Instance = USART2;
    modbus_handle.Init.BaudRate = 9600;
    modbus_handle.Init.WordLength = UART_WORDLENGTH_8B;
    modbus_handle.Init.StopBits = UART_STOPBITS_2;
    modbus_handle.Init.Parity = UART_PARITY_NONE;
    modbus_handle.Init.Mode = UART_MODE_TX_RX;
    modbus_handle.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    HAL_UART_Init(&modbus_handle);
}

static void spi_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF5_SPI1;
    gpio.Pin = GPIO_PIN_7; /* MOSI */
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_6; /* MISO */
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_5; /* SCK */
    HAL_GPIO_Init(GPIOA, &gpio);

    /* PA0: W5500 RESET, PA8: W5500 CS, PA4: RS-485 DE/RE */
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_8 | GPIO_PIN_4;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
    HAL_Delay(1);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);

    spi_handle.Instance = SPI1;
    spi_handle.Init.Mode = SPI_MODE_MASTER;
    spi_handle.Init.Direction = SPI_DIRECTION_2LINES;
    spi_handle.Init.DataSize = SPI_DATASIZE_8BIT;
    spi_handle.Init.CLKPolarity = SPI_POLARITY_LOW;
    spi_handle.Init.CLKPhase = SPI_PHASE_2EDGE;
    spi_handle.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
    spi_handle.Init.FirstBit = SPI_FIRSTBIT_MSB;
    spi_handle.Init.TIMode = SPI_TIMODE_DISABLED;
    spi_handle.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLED;
    spi_handle.Init.NSS = SPI_NSS_SOFT;
    HAL_SPI_Init(&spi_handle);
}

static void spi_transfer(const uint8_t *tx, uint8_t *rx, uint16_t len)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);
    HAL_SPI_TransmitReceive(&spi_handle, (uint8_t *)tx, rx, len, 100U);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
}

static uint16_t crc16_modbus(const uint8_t *data, uint16_t len)
{
    uint16_t crc = 0xFFFFU;
    for (uint16_t i = 0U; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 1U) ? (uint16_t)((crc >> 1U) ^ 0xA001U) : (uint16_t)(crc >> 1U);
        }
    }
    return crc;
}

int main(void)
{
    HAL_Init();
    debug_init();
    modbus_init();
    spi_init();
    debug_write("w5500-modbus ready\n");
    debug_write("SPI CPOL=1 CPHA=1, TCP 502 <-> RTU 9600\n");

    /* W5500 version register read: SPI command 0x00, address 0x00. */
    uint8_t tx[3] = {0x00U, 0x00U, 0x00U};
    uint8_t rx[3] = {0, 0, 0};
    spi_transfer(tx, rx, 3U);
    char buf[10];
    buf[0] = 'v'; buf[1] = 'e'; buf[2] = 'r'; buf[3] = '='; buf[4] = '0'; buf[5] = 'x';
    const char *hex = "0123456789ABCDEF";
    buf[6] = hex[(rx[2] >> 4) & 0xFU];
    buf[7] = hex[rx[2] & 0xFU];
    buf[8] = '\n';
    HAL_UART_Transmit(&debug_handle, (uint8_t *)buf, 9U, HAL_MAX_DELAY);

    for (;;) {
        /* Modbus RTU read-holdings frame: slave 1, function 3, start 0, count 2. */
        uint8_t frame[8] = {0x01U, 0x03U, 0x00U, 0x00U, 0x00U, 0x02U, 0x00U, 0x00U};
        uint16_t crc = crc16_modbus(frame, 6U);
        frame[6] = (uint8_t)(crc & 0xFFU);
        frame[7] = (uint8_t)(crc >> 8);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
        HAL_UART_Transmit(&modbus_handle, frame, 8U, 100U);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
        uint8_t resp[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
        if (HAL_UART_Receive(&modbus_handle, resp, 9U, 500U) == HAL_OK) {
            debug_write("rtu ok\n");
        } else {
            debug_write("rtu fail\n");
        }
        HAL_Delay(1000);
    }
}
