#include "stm32f4xx_hal.h"
#include <string.h>

static PCD_HandleTypeDef hpcd;
static volatile uint32_t button_pressed;
static volatile uint32_t configured;

static const uint8_t device_desc[18] = {
    0x12, 0x01, 0x00, 0x02, 0x00, 0x00, 0x00, 0x08,
    0x83, 0x04, 0x34, 0x12, 0x00, 0x01, 0x01, 0x02, 0x03, 0x01
};
static const uint8_t config_desc[34] = {
    0x09, 0x02, 34, 0, 0x01, 0x01, 0x00, 0x40, 0x01,
    0x09, 0x04, 0x01, 0x00, 0x01, 0x03, 0x01, 0x01, 0x00,
    0x09, 0x21, 0x10, 0x01, 0x00, 0x01, 0x22, 68, 0,
    0x07, 0x05, 0x81, 0x03, 0x08, 0x00, 0x0A
};
static const uint8_t hid_desc[9] = {
    0x09, 0x21, 0x10, 0x01, 0x00, 0x01, 0x22, 68, 0
};
static const uint8_t report_desc[68] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x05, 0x07,
    0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x05, 0x81, 0x02, 0x05, 0x08,
    0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x01, 0x81, 0x02, 0x05, 0x01,
    0x19, 0x00, 0x29, 0x65, 0x15, 0x00, 0x25, 0x65,
    0x75, 0x08, 0x95, 0x06, 0x81, 0x02, 0x05, 0x08,
    0x09, 0x01, 0x31, 0x75, 0x01, 0x95, 0x01, 0x91, 0x02, 0xC0
};
static const uint8_t zero_report[8] = {0, 0, 0, 0, 0, 0, 0, 0};
static const uint8_t set_report_buf[8] = {0, 0, 0, 0, 0, 0, 0, 0};

static const uint8_t *ep0_tx_ptr;
static uint16_t ep0_tx_remaining;

static void ep0_send_next_chunk(void)
{
    uint16_t chunk = ep0_tx_remaining > 8U ? 8U : ep0_tx_remaining;
    HAL_PCD_EP_Transmit(&hpcd, 0x80U, (uint8_t *)ep0_tx_ptr, (uint32_t)chunk);
    ep0_tx_ptr += chunk;
    ep0_tx_remaining = (uint16_t)(ep0_tx_remaining - chunk);
}

static void ep0_start_transfer(const uint8_t *data, uint16_t len)
{
    ep0_tx_ptr = data;
    ep0_tx_remaining = len;
    ep0_send_next_chunk();
}

static void ep0_zlp(void)
{
    ep0_tx_ptr = zero_report;
    ep0_tx_remaining = 0U;
    HAL_PCD_EP_Transmit(&hpcd, 0x80U, (uint8_t *)zero_report, 0U);
}

void HAL_PCD_DataInStageCallback(PCD_HandleTypeDef *hpcd_ptr, uint8_t epnum)
{
    if (epnum == 0U) {
        if (ep0_tx_remaining > 0U) {
            ep0_send_next_chunk();
        } else {
            (void)USB_EP0_OutStart(hpcd_ptr->Instance, 0U, (uint8_t *)hpcd_ptr->Setup);
        }
    }
}

void HAL_PCD_DataOutStageCallback(PCD_HandleTypeDef *hpcd_ptr, uint8_t epnum)
{
    if (epnum == 0U) {
        ep0_zlp();
    }
}

void HAL_PCD_SetupStageCallback(PCD_HandleTypeDef *hpcd_ptr)
{
    uint8_t bm = (uint8_t)hpcd_ptr->Setup[0];
    uint8_t req = (uint8_t)hpcd_ptr->Setup[1];
    uint16_t wvalue = (uint16_t)((uint16_t)hpcd_ptr->Setup[2] | ((uint16_t)hpcd_ptr->Setup[3] << 8));
    uint16_t wlen = (uint16_t)((uint16_t)hpcd_ptr->Setup[4] | ((uint16_t)hpcd_ptr->Setup[5] << 8));

    if (bm == 0x80U) {
        switch (req) {
            case 0x06:
                if (wvalue == 0x01U) {
                    ep0_start_transfer(device_desc, 18U);
                } else if (wvalue == 0x02U) {
                    ep0_start_transfer(config_desc, 34U);
                } else if (wvalue == 0x21U) {
                    ep0_start_transfer(hid_desc, 9U);
                } else if (wvalue == 0x22U) {
                    ep0_start_transfer(report_desc, 68U);
                } else {
                    HAL_PCD_EP_SetStall(hpcd_ptr, 0x80U);
                }
                break;
            case 0x03:
                ep0_start_transfer((const uint8_t *)"\x01", 1U);
                break;
            case 0x01:
                ep0_start_transfer(zero_report, 8U);
                break;
            case 0x02:
                ep0_start_transfer((const uint8_t *)"\x00", 1U);
                break;
            default:
                HAL_PCD_EP_SetStall(hpcd_ptr, 0x80U);
                break;
        }
    } else if (bm == 0x00U) {
        switch (req) {
            case 0x05:
                HAL_PCD_SetAddress(hpcd_ptr, (uint8_t)wvalue);
                ep0_zlp();
                break;
            case 0x09:
                if (wvalue == 1U) {
                    HAL_PCD_EP_Open(hpcd_ptr, 0x81U, 8U, EP_TYPE_INTR);
                    configured = 1U;
                } else {
                    HAL_PCD_EP_Close(hpcd_ptr, 0x81U);
                    configured = 0U;
                }
                ep0_zlp();
                break;
            default:
                HAL_PCD_EP_SetStall(hpcd_ptr, 0x80U);
                break;
        }
    } else if (bm == 0x21U) {
        switch (req) {
            case 0x0B:
            case 0x0A:
                ep0_zlp();
                break;
            case 0x09:
                HAL_PCD_EP_Receive(hpcd_ptr, 0x00U, (uint8_t *)set_report_buf, (uint32_t)wlen);
                break;
            default:
                HAL_PCD_EP_SetStall(hpcd_ptr, 0x80U);
                break;
        }
    } else {
        HAL_PCD_EP_SetStall(hpcd_ptr, 0x80U);
    }
}

void OTG_FS_IRQHandler(void)
{
    HAL_PCD_IRQHandler(&hpcd);
}

static void button_pending(void);

static void button_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOA, &gpio);

    EXTI_ConfigTypeDef exti = {0};
    EXTI_HandleTypeDef exti_handle;
    exti.Line = EXTI_LINE_0;
    exti.Mode = EXTI_MODE_INTERRUPT;
    exti.Trigger = EXTI_TRIGGER_FALLING;
    exti.GPIOSel = EXTI_GPIOA;
    HAL_EXTI_GetHandle(&exti_handle, EXTI_LINE_0);
    HAL_EXTI_SetConfigLine(&exti_handle, &exti);
    HAL_EXTI_RegisterCallback(&exti_handle, HAL_EXTI_COMMON_CB_ID, button_pending);
    HAL_NVIC_SetPriority(EXTI0_IRQn, 2U, 0U);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);
}

static void button_pending(void)
{
    button_pressed = 1U;
}

static void send_key(uint8_t code)
{
    uint8_t report[8] = {0, 0, code, 0, 0, 0, 0, 0};
    HAL_PCD_EP_Transmit(&hpcd, 0x81U, report, 8U);
    HAL_Delay(50);
    HAL_PCD_EP_Transmit(&hpcd, 0x81U, (uint8_t *)zero_report, 8U);
    HAL_Delay(50);
}

static void send_sequence(void)
{
    send_key(0x0BU);
    send_key(0x08U);
    send_key(0x0FU);
    send_key(0x0FU);
    send_key(0x12U);
}

int main(void)
{
    HAL_Init();
    button_init();

    hpcd.Instance = USB_OTG_FS;
    hpcd.Init.dev_endpoints = 2U;
    hpcd.Init.Host_channels = 0U;
    hpcd.Init.dma_enable = 0U;
    hpcd.Init.speed = PCD_SPEED_FULL;
    hpcd.Init.ep0_mps = 8U;
    hpcd.Init.phy_itface = PCD_PHY_EMBEDDED;
    hpcd.Init.Sof_enable = 0U;
    hpcd.Init.low_power_enable = 0U;
    hpcd.Init.lpm_enable = 0U;
    hpcd.Init.battery_charging_enable = 0U;
    hpcd.Init.vbus_sensing_enable = 0U;
    hpcd.Init.use_dedicated_ep1 = 0U;
    hpcd.Init.use_external_vbus = 0U;
    HAL_PCD_Init(&hpcd);
    HAL_PCD_EP_Open(&hpcd, 0x80U, 8U, EP_TYPE_CTRL);
    HAL_PCD_EP_Open(&hpcd, 0x00U, 8U, EP_TYPE_CTRL);
    HAL_PCD_Start(&hpcd);

    for (;;) {
        if (button_pressed && configured) {
            button_pressed = 0U;
            send_sequence();
        }
        HAL_Delay(10);
    }
}
