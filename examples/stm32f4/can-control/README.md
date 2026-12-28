# can-control — STM32F407 CAN control template

## 目的

Template for CAN-based motor control on CAN1: accept setpoint/feedback
frames, run a pure C99 PID, and reply with the computed output. M3508
motor and SBUS input are optional extensions of this single-CAN core.

## 原理

PA11/PA12 are `GPIO_AF9_CAN1` pins. `HAL_CAN_Init()` configures CAN1 at
500 kHz (prescaler 8, SJW 1TQ, BS1 13TQ, BS2 2TQ, normal mode) from the
42 MHz APB1 clock. A 32-bit ID-mask filter bank 0 accepts all frames into
FIFO0; `CAN_IT_RX_FIFO0_MSG_PENDING` drives `HAL_CAN_RxFifo0MsgPendingCallback`.
Frames with DLC >= 2 carry setpoint (bytes 0-1, LE) and feedback (bytes
2-3, LE); the PID (kp 2.0, ki 0.1, kd 0.05, output clamp +/-10000)
computes a reply sent at ID 0x200. A hello frame (ID 0x100) is sent at
startup. Status prints over USART2 (PA2/PA3, 115200 8N1). Independent
rewrite; reference TiTyBakaNeko/stm32-can-control-template (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| CAN1 TX | PA11 | CAN transceiver, 500 kHz |
| CAN1 RX | PA12 | CAN transceiver, 500 kHz |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `can ready`, then `pid ok` for each valid
received frame. The board transmits a hello frame (ID 0x100) at startup
and replies at ID 0x200 with the PID output and echoed setpoint.

## 构建

```sh
cmake -S examples/stm32f4/can-control -B build/can-control \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/can-control
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with a CAN
transceiver and a second CAN node sending setpoint/feedback frames.

## 状态

Build VERIFIED (Round 9). Hardware INCONCLUSIVE — CAN terminal and
M3508/SBUS availability were not confirmed and flashing/CAN traffic
were not run.
