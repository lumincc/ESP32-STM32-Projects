# gpio-interrupt-both — STM32F407 both-edge GPIO interrupt

## 目的

Handle GPIO interrupts on PA0 on both rising and falling edges,
counting each edge type separately with a 20 ms debounce, and
reporting over USART2. Distinct from `gpio-interrupt`, which
handles falling edges only.

## 原理

PA0 is a pull-up GPIO input wired to a button (or jumper) to GND.
EXTI line 0 is configured with `EXTI_TRIGGER_RISING_FALLING`,
`HAL_EXTI_GetHandle`/`HAL_EXTI_SetConfigLine` and
`HAL_EXTI_RegisterCallback`. `EXTI0_IRQHandler` calls
`HAL_EXTI_IRQHandler`; the callback reads the pin level to
classify the edge, drops edges within 20 ms of the previous
accepted edge, and prints `rising=`/`falling=` plus running
totals over USART2 (PA2/PA3, 115200 8N1). Independent rewrite
of the local Hardware direction, ported from bare-metal F103
thinking to F4 HAL. No external hardware is needed beyond a
button or jumper on PA0.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| Button / jumper | PA0 (pull-up) | Falling and rising edges |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `gpio-interrupt-both ready`, then
per accepted edge: `rising=` or `falling=` with the total edge
count, followed by `rising_total=` and `falling_total=`.

## 构建

```sh
cmake -S examples/stm32f4/gpio-interrupt-both -B build/gpio-interrupt-both \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/gpio-interrupt-both
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
toggling PA0 and observing rising/falling reports on USART2
(PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 32). Hardware INCONCLUSIVE — on-board GPIO
availability was not confirmed and flashing was not run.
