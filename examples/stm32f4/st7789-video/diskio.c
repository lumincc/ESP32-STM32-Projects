#include "diskio.h"
#include "stm32f4xx_hal.h"
#include <string.h>

static SPI_HandleTypeDef *sd_spi;
static uint8_t sd_cs_pin = GPIO_PIN_1;
static GPIO_TypeDef *sd_cs_port = GPIOB;

static void sd_cs_low(void)
{
    HAL_GPIO_WritePin(sd_cs_port, sd_cs_pin, GPIO_PIN_RESET);
}

static void sd_cs_high(void)
{
    HAL_GPIO_WritePin(sd_cs_port, sd_cs_pin, GPIO_PIN_SET);
}

static uint8_t spi_xfer(uint8_t value)
{
    uint8_t rx = 0U;
    HAL_SPI_TransmitReceive(sd_spi, &value, &rx, 1U, 100U);
    return rx;
}

static uint8_t sd_cmd(uint8_t cmd, uint32_t arg, uint8_t crc)
{
    uint8_t buf[6];
    buf[0] = (uint8_t)(0x40U | cmd);
    buf[1] = (uint8_t)(arg >> 24);
    buf[2] = (uint8_t)(arg >> 16);
    buf[3] = (uint8_t)(arg >> 8);
    buf[4] = (uint8_t)arg;
    buf[5] = crc;
    sd_cs_low();
    uint8_t i;
    for (i = 0U; i < 6U; i++) {
        spi_xfer(buf[i]);
    }
    uint8_t tries = 0U;
    uint8_t resp = 0xFFU;
    while (tries < 20U) {
        resp = spi_xfer(0xFFU);
        if (resp != 0xFFU) {
            break;
        }
        tries++;
    }
    sd_cs_high();
    return resp;
}

void diskio_set_spi(SPI_HandleTypeDef *spi, GPIO_TypeDef *port, uint16_t pin)
{
    sd_spi = spi;
    sd_cs_port = port;
    sd_cs_pin = pin;
}

DSTATUS disk_initialize(BYTE pdrv)
{
    if (pdrv != 0U || sd_spi == NULL) {
        return RES_ERROR;
    }
    uint8_t i;
    for (i = 0U; i < 10U; i++) {
        spi_xfer(0xFFU);
    }
    if (sd_cmd(0U, 0U, 0x95U) == 0x01U) {
        uint32_t tries = 0U;
        while (tries < 20000U && sd_cmd(8U, 0x00000100U, 0x87U) != 0x01U) {
            tries++;
        }
        uint32_t tries2 = 0U;
        while (tries2 < 20000U && sd_cmd(55U, 0U, 0x01U) != 0x01U) {
            tries2++;
        }
        uint32_t tries3 = 0U;
        while (tries3 < 20000U && sd_cmd(41U, 0x40000000U, 0x01U) != 0x00U) {
            tries3++;
        }
        if (sd_cmd(2U, 0U, 0x01U) != 0x00U) {
            return RES_ERROR;
        }
        if (sd_cmd(3U, 0U, 0x01U) != 0x00U) {
            return RES_ERROR;
        }
        sd_cmd(16U, 512U, 0x01U);
        return 0U;
    }
    return RES_ERROR;
}

DSTATUS disk_status(BYTE pdrv)
{
    return (pdrv == 0U) ? 0U : RES_ERROR;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, DWORD sector, UINT count)
{
    if (pdrv != 0U || sd_spi == NULL) {
        return RES_ERROR;
    }
    UINT i;
    for (i = 0U; i < count; i++) {
        uint32_t addr = (sector + i) * 512U;
        if (sd_cmd(17U, addr, 0x01U) != 0x00U) {
            return RES_ERROR;
        }
        sd_cs_low();
        uint8_t tries = 0U;
        while (tries < 20U && spi_xfer(0xFFU) != 0xFEU) {
            tries++;
        }
        uint16_t j;
        for (j = 0U; j < 512U; j++) {
            buff[(i * 512U) + j] = spi_xfer(0xFFU);
        }
        spi_xfer(0xFFU);
        spi_xfer(0xFFU);
        sd_cs_high();
    }
    return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, DWORD sector, UINT count)
{
    (void)pdrv;
    (void)buff;
    (void)sector;
    (void)count;
    return RES_ERROR;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    (void)buff;
    if (pdrv != 0U) {
        return RES_ERROR;
    }
    if (cmd == CTRL_SYNC) {
        return RES_OK;
    }
    return RES_ERROR;
}
