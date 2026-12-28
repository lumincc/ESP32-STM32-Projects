# usart — STM32F407 USART echo with interrupt

## 目的

Echo every received byte back over USART2 using interrupt-driven
receive, reporting readiness at startup.

## 原理

USART2 (PA2/PA3, `GPIO_AF7_USART2`, 115200 8N1) starts an
interrupt receive with `HAL_UART_Receive_IT`. Each byte routes
through `USART2_IRQHandler` to `HAL_UART_IRQHandler`, and
`HAL_UART_RxCpltCallback` transmits the byte back and re-arms
the receive. No external hardware is needed. Independent
rewrite; reference the local STM32 tutorial archive lesson 03
(串口) and Hardware/USART direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `usart ready`, then every byte sent
on PA3 is echoed back on PA2.

## 构建

```sh
cmake -S examples/stm32f4/usart -B build/usart \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/usart
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
sending bytes on USART2 and checking the echo.

## 状态

Build VERIFIED (Round 27). Hardware INCONCLUSIVE — on-board
USART behavior was not flashed or observed.
