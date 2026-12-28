#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static ADC_HandleTypeDef adc_handle;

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

static void adc_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_4;
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &gpio);

    adc_handle.Instance = ADC1;
    adc_handle.Init.ClockPrescaler = ADC_CLOCKPRESCALER_PCLK_DIV2;
    adc_handle.Init.Resolution = ADC_RESOLUTION_12B;
    adc_handle.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    adc_handle.Init.ScanConvMode = DISABLE;
    adc_handle.Init.EOCSelection = ADC_EOC_SEQ_CONV;
    adc_handle.Init.ContinuousConvMode = DISABLE;
    adc_handle.Init.NbrOfConversion = 1U;
    adc_handle.Init.DiscontinuousConvMode = DISABLE;
    adc_handle.Init.NbrOfDiscConversion = 1U;
    adc_handle.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    adc_handle.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    adc_handle.Init.DMAContinuousRequests = DISABLE;
    HAL_ADC_Init(&adc_handle);

    ADC_ChannelConfTypeDef ch = {0};
    ch.Channel = ADC_CHANNEL_4;
    ch.Rank = 1U;
    ch.SamplingTime = ADC_SAMPLETIME_15CYCLES;
    HAL_ADC_ConfigChannel(&adc_handle, &ch);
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

int main(void)
{
    HAL_Init();
    uart_init();
    adc_init();
    uart_write("light-sensor ready\n");

    for (;;) {
        uint32_t sum = 0U;
        uint32_t count = 0U;
        for (int i = 0; i < 8; i++) {
            if (HAL_ADC_Start(&adc_handle) == HAL_OK &&
                HAL_ADC_PollForConversion(&adc_handle, 10U) == HAL_OK) {
                sum += HAL_ADC_GetValue(&adc_handle);
                count++;
            }
        }
        uint32_t value = count ? sum / count : 0U;
        uint32_t mv = (value * 3300U) / 4095U;
        /* Heuristic: photoresistor divider — high voltage = dark, low = bright.
         * Map 3300 mV (dark, 0%) to 500 mV (bright, 100%). Uncalibrated. */
        uint32_t bright_pct = 0U;
        if (mv >= 3300U) {
            bright_pct = 0U;
        } else if (mv <= 500U) {
            bright_pct = 100U;
        } else {
            bright_pct = ((3300U - mv) * 100U) / (3300U - 500U);
        }
        uart_write("adc=");
        print_u16((uint16_t)value);
        uart_write("mv=");
        print_u16((uint16_t)mv);
        uart_write("bright_pct=");
        print_u16((uint16_t)bright_pct);
        HAL_Delay(500);
    }
}
