# gpio-interrupt — STM32F407 PA0 EXTI

## 目的

Print a message over UART whenever a button press triggers a falling-edge
interrupt on PA0.

## 原理

PA0 is a pull-up input. `HAL_EXTI_GetHandle()` and
`HAL_EXTI_SetConfigLine()` configure EXTI line 0 for falling-edge
interrupts with `EXTI_GPIOA` selection; `HAL_EXTI_RegisterCallback()`
registers the pending callback, and `EXTI0_IRQHandler()` calls
`HAL_EXTI_IRQHandler()`. The callback prints `interrupt PA0` over
USART2 (PA2/PA3, 115200 8N1).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| Button input | PA0 (pull-up) | Button to GND; no external device needed beyond a button |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ready`. Each falling edge on PA0 prints
`interrupt PA0`.

## 构建

```sh
cmake -S examples/stm32f4/gpio-interrupt -B build/gpio-interrupt \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/gpio-interrupt
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify by pressing the
button and watching for `interrupt PA0` on the serial monitor.

## 状态

Build VERIFIED (Round 3). Hardware interrupt behavior INCONCLUSIVE —
flashing and button verification were not run.
