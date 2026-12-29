# uart-echo-it — STM32F407 USART1 interrupt echo

## 目的

Echo every received byte over USART1 using interrupt-driven
receive and transmit, with no blocking waits in the main loop.
Distinct from `uart-echo` (blocking single-byte echo on USART2)
and `usart` (blocking transmit inside the receive callback).

## 原理

PA9/PA10 are `GPIO_AF7_USART1` at 115200 8N1. `HAL_UART_Receive_IT`
arms a one-byte receive; `USART1_IRQHandler` calls
`HAL_UART_IRQHandler`, and `HAL_UART_RxCpltCallback` stores the
byte in `pending_byte` and starts `HAL_UART_Transmit_IT`.
`HAL_UART_TxCpltCallback` clears `tx_busy`, so a byte received
while a previous echo was sending is transmitted next. The main
loop only idles with `HAL_Delay`. Independent rewrite of the
local lesson-03 (serial) direction, ported from bare-metal F103
thinking to F4 HAL. No external hardware is needed.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX | PA9 | No external device needed |
| USART1 RX | PA10 | No external device needed |

## 预期行为

After flashing, UART prints `uart-echo-it ready`, then every
received byte is echoed back on the same port.

## 构建

```sh
cmake -S examples/stm32f4/uart-echo-it -B build/uart-echo-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/uart-echo-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
sending bytes on USART1 (PA9/PA10, 115200 8N1) and observing
the echoes.

## 状态

Build VERIFIED (Round 34). Hardware INCONCLUSIVE — on-board UART
availability was not confirmed and flashing was not run.
