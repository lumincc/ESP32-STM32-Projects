#include "stm32f4xx_hal.h"
#include <string.h>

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

#define INA219_ADDR (0x48U << 1)

static HAL_StatusTypeDef ina219_write(uint8_t reg, uint16_t value)
{
    uint8_t buf[2] = {(uint8_t)(value >> 8), (uint8_t)value};
    return HAL_I2C_Mem_Write(&i2c_handle, INA219_ADDR, reg, I2C_MEMADD_SIZE_8BIT, buf, 2U, 100U);
}

static HAL_StatusTypeDef ina219_read(uint8_t reg, uint16_t *value)
{
    uint8_t buf[2] = {0, 0};
    HAL_StatusTypeDef status = HAL_I2C_Mem_Read(&i2c_handle, INA219_ADDR, reg, I2C_MEMADD_SIZE_8BIT, buf, 2U, 100U);
    if (status == HAL_OK) {
        *value = (uint16_t)((uint16_t)buf[0] << 8 | buf[1]);
    }
    return status;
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

static void print_signed(int16_t v)
{
    if (v < 0) {
        uart_write("-");
        print_u16((uint16_t)(-v));
    } else {
        print_u16((uint16_t)v);
    }
}

int main(void)
{
    HAL_Init();
    uart_init();
    i2c1_init();
    uart_write("ina219 ready\n");

    if (HAL_I2C_IsDeviceReady(&i2c_handle, INA219_ADDR, 2U, 100U) != HAL_OK) {
        uart_write("no device\n");
        for (;;) {
            HAL_Delay(100);
        }
    }

    ina219_write(0x00U, 0x0000U);
    ina219_write(0x05U, 0x0000U);
    ina219_write(0x02U, 0x0000U);
    ina219_write(0x04U, 0x0000U);
    ina219_write(0x03U, 0x0000U);
    ina219_write(0x00U, 0x3997U);

    for (;;) {
        uint16_t shunt_mv = 0U;
        uint16_t bus_mv = 0U;
        uint16_t power = 0U;
        if (ina219_read(0x01U, &shunt_mv) != HAL_OK ||
            ina219_read(0x02U, &bus_mv) != HAL_OK ||
            ina219_read(0x03U, &power) != HAL_OK) {
            uart_write("read fail\n");
            HAL_Delay(200);
            continue;
        }
        uint16_t shunt_mv_signed = (uint16_t)(shunt_mv & 0x8000U ? (uint16_t)(0U - (uint16_t)(shunt_mv & 0x7FFFU)) : shunt_mv);
        uart_write("shunt_mv=");
        print_signed((int16_t)shunt_mv_signed);
        uart_write("bus_mv=");
        print_u16((uint16_t)(bus_mv >> 1));
        uart_write("power=");
        print_u16(power);
        HAL_Delay(500);
    }
}
