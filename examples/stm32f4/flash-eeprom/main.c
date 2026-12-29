#include "stm32f4xx_hal.h"
#include <string.h>

/* Sector 11 of the STM32F407 (0x080E0000, 128 KiB) is kept free of
 * firmware code by the linker script FLASH size of 1 MiB total; the
 * emulation store uses the first 256 words of that sector. */
#define EEPROM_BASE_ADDR 0x080E0000UL
#define EEPROM_WORD_COUNT 256U
#define EEPROM_MAGIC 0x45504552UL /* "EEPR" */

static UART_HandleTypeDef uart_handle;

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

static uint32_t flash_word(uint32_t index)
{
    return *(volatile uint32_t *)(EEPROM_BASE_ADDR + index * 4U);
}

static void flash_program_word(uint32_t index, uint32_t value)
{
    HAL_FLASH_Unlock();
    HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, EEPROM_BASE_ADDR + index * 4U, value);
    HAL_FLASH_Lock();
}

static void flash_erase_sector(void)
{
    FLASH_EraseInitTypeDef erase = {0};
    uint32_t sector_error = 0U;
    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Banks = FLASH_BANK_1;
    erase.Sector = FLASH_SECTOR_11;
    erase.NbSectors = 1U;
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
    HAL_FLASH_Unlock();
    HAL_FLASHEx_Erase(&erase, &sector_error);
    HAL_FLASH_Lock();
}

static void print_u32(uint32_t v)
{
    char buf[11];
    buf[0] = (char)('0' + ((v / 100000000U) % 10U));
    buf[1] = (char)('0' + ((v / 10000000U) % 10U));
    buf[2] = (char)('0' + ((v / 1000000U) % 10U));
    buf[3] = (char)('0' + ((v / 100000U) % 10U));
    buf[4] = (char)('0' + ((v / 10000U) % 10U));
    buf[5] = (char)('0' + ((v / 1000U) % 10U));
    buf[6] = (char)('0' + ((v / 100U) % 10U));
    buf[7] = (char)('0' + ((v / 10U) % 10U));
    buf[8] = (char)('0' + (v % 10U));
    buf[9] = '\n';
    HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 10U, HAL_MAX_DELAY);
}

/* Append-only log: scan from word 1 for the first erased slot
 * (0xFFFFFFFF), program (sequence, value), and read back the
 * last valid record. Erased flash reads 0xFFFFFFFF. */
static uint32_t eeprom_find_next(void)
{
    uint32_t i;
    for (i = 1U; i < EEPROM_WORD_COUNT; i++) {
        if (flash_word(i) == 0xFFFFFFFFUL) {
            return i;
        }
    }
    return 0U; /* full */
}

static uint32_t eeprom_last_value(uint32_t *seq_out)
{
    uint32_t i;
    uint32_t last_seq = 0U;
    uint32_t last_value = 0U;
    for (i = 1U; i < EEPROM_WORD_COUNT; i++) {
        uint32_t seq = flash_word(i);
        if (seq == 0xFFFFFFFFUL) {
            break;
        }
        last_seq = seq;
        last_value = flash_word(i + 1U);
        i++;
    }
    if (seq_out != NULL) {
        *seq_out = last_seq;
    }
    return last_value;
}

static void eeprom_init(void)
{
    if (flash_word(0) != EEPROM_MAGIC) {
        flash_erase_sector();
        flash_program_word(0U, EEPROM_MAGIC);
    }
}

static void eeprom_store(uint32_t value)
{
    uint32_t seq = 0U;
    uint32_t slot = eeprom_find_next();
    if (slot == 0U) {
        flash_erase_sector();
        flash_program_word(0U, EEPROM_MAGIC);
        slot = 1U;
    }
    (void)eeprom_last_value(&seq);
    flash_program_word(slot, seq + 1U);
    flash_program_word(slot + 1U, value);
}

int main(void)
{
    HAL_Init();
    uart_init();
    eeprom_init();

    uint32_t seq = 0U;
    uint32_t last = eeprom_last_value(&seq);
    uart_write("flash-eeprom ready\n");
    uart_write("last_seq=");
    print_u32(seq);
    uart_write("last_value=");
    print_u32(last);

    eeprom_store(12345U);
    last = eeprom_last_value(&seq);
    uart_write("after_store_seq=");
    print_u32(seq);
    uart_write("after_store_value=");
    print_u32(last);
    uart_write("flash-eeprom done\n");

    for (;;) {
        HAL_Delay(100);
    }
}
