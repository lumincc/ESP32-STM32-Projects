#include "stm32f4xx_hal.h"
#include <string.h>

#define M24C64_ADDR7 (0x50U)
#define M24C64_PAGE_BYTES (32U)
#define M24C64_PAGES (256U)
#define M24C64_TOTAL (M24C64_PAGES * M24C64_PAGE_BYTES)

static UART_HandleTypeDef uart_handle;
static I2C_HandleTypeDef i2c_handle;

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

static void i2c1_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;
    gpio.Pin = GPIO_PIN_6;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_7;
    HAL_GPIO_Init(GPIOA, &gpio);

    i2c_handle.Instance = I2C1;
    i2c_handle.Init.ClockSpeed = 100000U;
    i2c_handle.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    i2c_handle.Init.DutyCycle = I2C_DUTYCYCLE_2;
    i2c_handle.Init.OwnAddress1 = 0U;
    i2c_handle.Init.OwnAddress2 = 0U;
    i2c_handle.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    i2c_handle.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(&i2c_handle);
}

static HAL_StatusTypeDef eeprom_write_page(uint16_t addr, uint8_t *data, uint16_t len)
{
    uint16_t written = 0U;
    while (written < len) {
        uint16_t offset = (uint16_t)(addr % M24C64_PAGE_BYTES);
        uint16_t chunk = (uint16_t)(M24C64_PAGE_BYTES - offset);
        if (chunk > (uint16_t)(len - written)) {
            chunk = (uint16_t)(len - written);
        }
        uint16_t current = (uint16_t)(addr + written);
        if (HAL_I2C_Mem_Write(&i2c_handle, M24C64_ADDR7 << 1, current, I2C_MEMADD_SIZE_16BIT,
                              data + written, chunk, 100U) != HAL_OK) {
            return HAL_ERROR;
        }
        written += chunk;
        HAL_Delay(5);
    }
    return HAL_OK;
}

static HAL_StatusTypeDef eeprom_read(uint16_t addr, uint8_t *data, uint16_t len)
{
    return HAL_I2C_Mem_Read(&i2c_handle, M24C64_ADDR7 << 1, addr, I2C_MEMADD_SIZE_16BIT,
                            data, len, 100U);
}

static void print_hex(uint8_t v)
{
    const char *hex = "0123456789ABCDEF";
    char buf[4];
    buf[0] = '0';
    buf[1] = 'x';
    buf[2] = hex[(v >> 4) & 0xFU];
    buf[3] = hex[v & 0xFU];
    HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 4U, HAL_MAX_DELAY);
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

int main(void)
{
    HAL_Init();
    uart_init();
    i2c1_init();
    uart_write("m24c64 ready\n");

    if (HAL_I2C_IsDeviceReady(&i2c_handle, M24C64_ADDR7 << 1, 2U, 100U) != HAL_OK) {
        uart_write("no device\n");
        for (;;) {
            HAL_Delay(100);
        }
    }

    /* Erase: fill all 256 pages with 0xFF. */
    uint8_t ff_page[M24C64_PAGE_BYTES];
    for (uint16_t i = 0U; i < M24C64_PAGE_BYTES; i++) {
        ff_page[i] = 0xFFU;
    }
    for (uint16_t page = 0U; page < M24C64_PAGES; page++) {
        if (eeprom_write_page((uint16_t)(page * M24C64_PAGE_BYTES), ff_page, M24C64_PAGE_BYTES) != HAL_OK) {
            uart_write("erase fail page=");
            print_u32(page);
            break;
        }
    }
    uart_write("erased\n");

    /* Test: write 40 bytes spanning a page boundary, then read back. */
    uint8_t data[40];
    for (uint16_t i = 0U; i < 40U; i++) {
        data[i] = (uint8_t)i;
    }
    if (eeprom_write_page(28U, data, 40U) != HAL_OK) {
        uart_write("write fail\n");
    } else {
        uint8_t back[40];
        if (eeprom_read(28U, back, 40U) == HAL_OK) {
            uint16_t ok = 1U;
            for (uint16_t i = 0U; i < 40U; i++) {
                if (back[i] != data[i]) {
                    ok = 0U;
                }
            }
            uart_write(ok ? "verify ok\n" : "verify mismatch\n");
            uart_write("byte28=");
            print_hex(back[0]);
            uart_write("byte67=");
            print_hex(back[39]);
        } else {
            uart_write("read fail\n");
        }
    }

    for (;;) {
        HAL_Delay(100);
    }
}
