#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static ADC_HandleTypeDef adc_handle;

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
    ch.SamplingTime = ADC_SAMPLETIME_3CYCLES;
    HAL_ADC_ConfigChannel(&adc_handle, &ch);
}

int main(void)
{
    HAL_Init();
    uart_init();
    adc_init();
    HAL_UART_Transmit(&uart_handle, (uint8_t *)"ready\n", 6U, HAL_MAX_DELAY);

    for (;;) {
        uint32_t value = 0U;
        if (HAL_ADC_Start(&adc_handle) == HAL_OK &&
            HAL_ADC_PollForConversion(&adc_handle, 10U) == HAL_OK) {
            value = HAL_ADC_GetValue(&adc_handle);
        }
        char buf[24];
        uint32_t mv = (value * 3300U) / 4095U;
        buf[0] = 'a'; buf[1] = 'd'; buf[2] = 'c'; buf[3] = '='; buf[4] = '0';
        buf[5] = '0'; buf[6] = '0'; buf[7] = '0'; buf[8] = '0';
        buf[9] = ' '; buf[10] = 'm'; buf[11] = 'v'; buf[12] = '='; buf[13] = '0';
        buf[14] = '0'; buf[15] = '0'; buf[16] = '0'; buf[17] = '0'; buf[18] = '\n';
        uint32_t d = value;
        for (int i = 8; i >= 4; i--) { buf[i] = '0' + (d % 10U); d /= 10U; }
        d = mv;
        for (int i = 17; i >= 13; i--) { buf[i] = '0' + (d % 10U); d /= 10U; }
        HAL_UART_Transmit(&uart_handle, (uint8_t *)buf, 19U, HAL_MAX_DELAY);
        HAL_Delay(500);
    }
}
