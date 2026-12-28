#include "stm32f4xx_hal.h"
#include <string.h>

static UART_HandleTypeDef uart_handle;
static CAN_HandleTypeDef can_handle;

typedef struct {
    float kp;
    float ki;
    float kd;
    float integral;
    float prev_error;
    float output_min;
    float output_max;
} pid_t;

static float pid_update(pid_t *pid, float setpoint, float measurement)
{
    float error = setpoint - measurement;
    pid->integral += error;
    float derivative = error - pid->prev_error;
    pid->prev_error = error;
    float out = pid->kp * error + pid->ki * pid->integral + pid->kd * derivative;
    if (out > pid->output_max) {
        out = pid->output_max;
    }
    if (out < pid->output_min) {
        out = pid->output_min;
    }
    return out;
}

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

static void can_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF9_CAN1;
    gpio.Pin = GPIO_PIN_11;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_12;
    HAL_GPIO_Init(GPIOA, &gpio);

    can_handle.Instance = CAN1;
    can_handle.Init.Prescaler = 8U;
    can_handle.Init.Mode = CAN_MODE_NORMAL;
    can_handle.Init.SyncJumpWidth = CAN_SJW_1TQ;
    can_handle.Init.TimeSeg1 = CAN_BS1_13TQ;
    can_handle.Init.TimeSeg2 = CAN_BS2_2TQ;
    can_handle.Init.TimeTriggeredMode = DISABLE;
    can_handle.Init.AutoBusOff = DISABLE;
    can_handle.Init.AutoWakeUp = DISABLE;
    can_handle.Init.AutoRetransmission = DISABLE;
    can_handle.Init.ReceiveFifoLocked = DISABLE;
    can_handle.Init.TransmitFifoPriority = DISABLE;
    HAL_CAN_Init(&can_handle);

    CAN_FilterTypeDef filter = {0};
    filter.FilterIdHigh = 0x0000U;
    filter.FilterIdLow = 0x0000U;
    filter.FilterMaskIdHigh = 0x0000U;
    filter.FilterMaskIdLow = 0x0000U;
    filter.FilterFIFOAssignment = CAN_FILTER_FIFO0;
    filter.FilterBank = 0U;
    filter.FilterMode = CAN_FILTERMODE_IDMASK;
    filter.FilterScale = CAN_FILTERSCALE_32BIT;
    filter.FilterActivation = CAN_FILTER_ENABLE;
    HAL_CAN_ConfigFilter(&can_handle, &filter);

    HAL_CAN_ActivateNotification(&can_handle, CAN_IT_RX_FIFO0_MSG_PENDING);
    HAL_NVIC_SetPriority(CAN1_RX0_IRQn, 2U, 0U);
    HAL_NVIC_EnableIRQ(CAN1_RX0_IRQn);
    HAL_CAN_Start(&can_handle);
}

static void can_send(uint32_t std_id, const uint8_t *data, uint8_t len)
{
    CAN_TxHeaderTypeDef tx = {0};
    uint32_t mailbox = 0U;
    tx.StdId = std_id;
    tx.IDE = CAN_ID_STD;
    tx.RTR = CAN_RTR_DATA;
    tx.DLC = len;
    tx.TransmitGlobalTime = DISABLE;
    HAL_CAN_AddTxMessage(&can_handle, &tx, data, &mailbox);
}

void CAN1_RX0_IRQHandler(void)
{
    HAL_CAN_IRQHandler(&can_handle);
}

void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef rx = {0};
    uint8_t data[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, &rx, data) == HAL_OK && rx.DLC >= 2U) {
        int16_t setpoint = (int16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
        int16_t feedback = (int16_t)((uint16_t)data[2] | ((uint16_t)data[3] << 8));
        static pid_t pid = {2.0f, 0.1f, 0.05f, 0.0f, 0.0f, -10000.0f, 10000.0f};
        float output = pid_update(&pid, (float)setpoint, (float)feedback);
        uint8_t out[4] = {
            (uint8_t)(uint16_t)output,
            (uint8_t)((uint16_t)output >> 8),
            (uint8_t)(uint16_t)setpoint,
            (uint8_t)((uint16_t)setpoint >> 8)
        };
        can_send(0x200U, out, 4U);
        uart_write("pid ok\n");
    }
}

int main(void)
{
    HAL_Init();
    uart_init();
    can_init();
    uart_write("can ready\n");

    uint8_t hello[2] = {0x01U, 0x02U};
    can_send(0x100U, hello, 2U);

    for (;;) {
        HAL_Delay(100);
    }
}
