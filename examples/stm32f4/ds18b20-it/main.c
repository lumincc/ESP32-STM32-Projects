#include "stm32f4xx_hal.h"
#include <string.h>

#define OW_MAX_DEVICES 4U

static UART_HandleTypeDef uart_handle;
static TIM_HandleTypeDef tim_handle;
static volatile uint32_t poll_count;
static volatile uint8_t poll_pending;
static uint8_t rom_table[OW_MAX_DEVICES][8];
static uint8_t device_count;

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

static void ow_gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
}

static void ow_delay_us(uint32_t us)
{
    /* Busy-wait at 84 MHz: each __NOP loop is about 2 cycles. */
    uint32_t cycles = us * 42U;
    uint32_t i;
    for (i = 0U; i < cycles; i++) {
        __NOP();
    }
}

static void ow_set_input(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);
}

static void ow_set_output(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
}

static uint8_t ow_reset(void)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
    ow_delay_us(500U);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
    ow_delay_us(70U);
    ow_set_input();
    ow_delay_us(60U);
    uint8_t presence = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) ? 0U : 1U;
    ow_set_output();
    return presence;
}

static void ow_write_bit(uint8_t bit)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
    ow_delay_us(10U);
    if (bit) {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
    }
    ow_delay_us(60U);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
    ow_delay_us(10U);
}

static uint8_t ow_read_bit(void)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
    ow_delay_us(10U);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
    ow_delay_us(20U);
    ow_set_input();
    ow_delay_us(10U);
    uint8_t bit = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) ? 1U : 0U;
    ow_set_output();
    ow_delay_us(50U);
    return bit;
}

static void ow_write_byte(uint8_t value)
{
    uint32_t i;
    for (i = 0U; i < 8U; i++) {
        ow_write_bit((uint8_t)((value >> i) & 1U));
    }
}

static uint8_t ow_read_byte(void)
{
    uint8_t value = 0U;
    uint32_t i;
    for (i = 0U; i < 8U; i++) {
        value |= (uint8_t)(ow_read_bit() << i);
    }
    return value;
}

/* ROM search: standard Dallas/Maxim traversal, one pass finds
 * every device; last_discrepancy tracks the branch to revisit. */
static uint8_t ow_search(uint8_t *rom)
{
    static uint8_t last_discrepancy;
    static uint8_t last_family;
    uint8_t id_bit = 0U;
    uint8_t cmp_id_bit = 0U;
    uint8_t search_direction = 0U;
    uint8_t discrepancy_found = 0U;
    uint32_t i;

    if (!ow_reset()) {
        last_discrepancy = 0U;
        return 0U;
    }
    ow_write_byte(0xF0U); /* SEARCH ROM */

    for (i = 1U; i <= 64U; i++) {
        id_bit = ow_read_bit();
        cmp_id_bit = ow_read_bit();
        if ((id_bit == 1U) && (cmp_id_bit == 1U)) {
            return 0U; /* no devices on the bus */
        }
        if (id_bit != cmp_id_bit) {
            search_direction = id_bit;
        } else if ((i < last_discrepancy) || (last_family != 0U)) {
            search_direction = (uint8_t)((rom[(i - 1U) / 8U] >> ((i - 1U) % 8U)) & 1U);
        } else {
            search_direction = 0U;
        }
        if ((search_direction == 1U) && (id_bit == 0U)) {
            last_discrepancy = (uint8_t)i;
            discrepancy_found = 1U;
        }
        if ((search_direction == 0U) && (id_bit == 1U)) {
            last_discrepancy = (uint8_t)i;
            discrepancy_found = 1U;
        }
        ow_write_bit(search_direction);
        rom[(i - 1U) / 8U] |= (uint8_t)(search_direction << ((i - 1U) % 8U));
    }
    if (!discrepancy_found) {
        last_discrepancy = 0U;
    }
    last_family = rom[0];
    return 1U;
}

static void tim_init(void)
{
    /* TIM2: 84 MHz / 84 = 1 MHz tick, period 999999 => 1 s. */
    tim_handle.Instance = TIM2;
    tim_handle.Init.Prescaler = 83U;
    tim_handle.Init.Period = 999999U;
    tim_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
    tim_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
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
    if (tim->Instance != TIM2) {
        return;
    }
    poll_count++;
    poll_pending = 1U;
}

static void print_hex_byte(uint8_t v)
{
    const char *hex = "0123456789ABCDEF";
    char buf[3];
    buf[0] = hex[(v >> 4) & 0xFU];
    buf[1] = hex[v & 0xFU];
    buf[2] = ' ';
    HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 3U, HAL_MAX_DELAY);
}

static void print_u16(uint16_t v)
{
    char buf[6];
    buf[0] = (char)('0' + ((v / 10000U) % 10U));
    buf[1] = (char)('0' + ((v / 1000U) % 10U));
    buf[2] = (char)('0' + ((v / 100U) % 10U));
    buf[3] = (char)('0' + ((v / 10U) % 10U));
    buf[4] = (char)('0' + (v % 10U));
    buf[5] = '\n';
    HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 6U, HAL_MAX_DELAY);
}

static void read_device_temp(uint8_t index)
{
    if (!ow_reset()) {
        return;
    }
    ow_write_byte(0x55U); /* MATCH ROM */
    uint32_t i;
    for (i = 0U; i < 8U; i++) {
        ow_write_byte(rom_table[index][i]);
    }
    ow_write_byte(0x44U); /* CONVERT T */
    HAL_Delay(1000);

    if (!ow_reset()) {
        return;
    }
    ow_write_byte(0x55U); /* MATCH ROM */
    for (i = 0U; i < 8U; i++) {
        ow_write_byte(rom_table[index][i]);
    }
    ow_write_byte(0xBEU); /* READ SCRATCHPAD */
    uint8_t low = ow_read_byte();
    uint8_t high = ow_read_byte();
    int16_t temp_x16 = (int16_t)((uint16_t)high << 8 | low);
    int16_t temp_x10 = (int16_t)((temp_x16 * 10) / 16);

    uart_write("dev=");
    print_u16((uint16_t)index);
    uart_write("rom=");
    for (i = 0U; i < 8U; i++) {
        print_hex_byte(rom_table[index][i]);
    }
    uart_write("\ntemp_x10=");
    if (temp_x10 < 0) {
        uart_write("-");
        print_u16((uint16_t)(-temp_x10));
    } else {
        print_u16((uint16_t)temp_x10);
    }
}

int main(void)
{
    HAL_Init();
    uart_init();
    ow_gpio_init();
    uart_write("ds18b20-it start\n");

    device_count = 0U;
    uint8_t rom[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    while ((device_count < OW_MAX_DEVICES) && ow_search(rom)) {
        uint32_t i;
        for (i = 0U; i < 8U; i++) {
            rom_table[device_count][i] = rom[i];
        }
        uart_write("found rom=");
        for (i = 0U; i < 8U; i++) {
            print_hex_byte(rom[i]);
        }
        uart_write("\n");
        device_count++;
    }
    uart_write("devices=");
    print_u16((uint16_t)device_count);

    if (device_count == 0U) {
        uart_write("no device\n");
    }

    tim_init();
    uart_write("ds18b20-it polling\n");

    for (;;) {
        if (poll_pending) {
            poll_pending = 0U;
            uint8_t idx;
            for (idx = 0U; idx < device_count; idx++) {
                read_device_temp(idx);
            }
        }
        HAL_Delay(10);
    }
}
