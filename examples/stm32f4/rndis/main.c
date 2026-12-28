#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static HCD_HandleTypeDef hhcd;
static volatile uint32_t host_connected;
static volatile uint32_t host_disconnected;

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

void OTG_FS_IRQHandler(void)
{
    HAL_HCD_IRQHandler(&hhcd);
}

void HAL_HCD_ConnectCallback(HCD_HandleTypeDef *hhcd_ptr)
{
    if (hhcd_ptr->Instance == USB_OTG_FS) {
        host_connected = 1U;
    }
}

void HAL_HCD_DisconnectCallback(HCD_HandleTypeDef *hhcd_ptr)
{
    if (hhcd_ptr->Instance == USB_OTG_FS) {
        host_disconnected = 1U;
    }
}

static void host_init(void)
{
    hhcd.Instance = USB_OTG_FS;
    hhcd.Init.dev_endpoints = 4U;
    hhcd.Init.Host_channels = 8U;
    hhcd.Init.dma_enable = 0U;
    hhcd.Init.speed = HCD_SPEED_FULL;
    hhcd.Init.ep0_mps = 64U;
    hhcd.Init.phy_itface = PCD_PHY_EMBEDDED;
    hhcd.Init.Sof_enable = 0U;
    hhcd.Init.low_power_enable = 0U;
    hhcd.Init.lpm_enable = 0U;
    hhcd.Init.battery_charging_enable = 0U;
    hhcd.Init.vbus_sensing_enable = 0U;
    hhcd.Init.use_dedicated_ep1 = 0U;
    hhcd.Init.use_external_vbus = 0U;
    HAL_HCD_Init(&hhcd);
    HAL_HCD_Start(&hhcd);
}

int main(void)
{
    HAL_Init();
    uart_init();
    host_init();
    uart_write("rndis host ready\n");

    for (;;) {
        if (host_connected) {
            host_connected = 0U;
            uart_write("host connected\n");
        }
        if (host_disconnected) {
            host_disconnected = 0U;
            uart_write("host disconnected\n");
        }
        HAL_Delay(100);
    }
}
