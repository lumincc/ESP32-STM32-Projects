# blink-it — STM32F407 timer-interrupt blink

## 目的

Toggle the on-board LED on PA5 every 250 ms using a TIM2 update
interrupt, reporting the toggle count and elapsed time over USART2.
Distinct from `blink`, which uses a `HAL_Delay` loop with no UART.

## 原理

PA5 is a push-pull GPIO output. TIM2 runs at 84 MHz; prescaler 83
gives a 1 MHz tick, and period 249999 gives a 250 ms update
interrupt. `HAL_TIM_Base_Start_IT` enables the interrupt,
`TIM2_IRQHandler` calls `HAL_TIM_IRQHandler`, and
`HAL_TIM_PeriodElapsedCallback` toggles PA5 and prints `blink=`
and `elapsed_ms=` (from `HAL_GetTick`). Independent rewrite of the
local lesson-01 (base) direction, ported from bare-metal F103
thinking to F4 HAL. No external hardware is needed.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| LED | PA5 | On-board LED only |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, the LED toggles every 250 ms and UART prints
`blink-it ready`, then `blink=NNNNNN` and `elapsed_ms=NNNNNN`
per toggle.

## 构建

```sh
cmake -S examples/stm32f4/blink-it -B build/blink-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/blink-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify the LED
cadence and the UART reports on USART2 (PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 32). Hardware INCONCLUSIVE — on-board LED
availability was not confirmed and flashing was not run.
