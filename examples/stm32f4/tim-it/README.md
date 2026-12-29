# tim-it — STM32F407 timer interrupt period/count

## 目的

Count TIM3 update interrupts at a 1 ms period and report the
interrupt count, the report delta, and the elapsed time over
USART2. Distinct from `tim` and `timer`, which use TIM2 at 1 s.

## 原理

TIM3 is clocked at 84 MHz; prescaler 83 gives a 1 MHz tick, and
period 999 gives a 1 ms update interrupt. `HAL_TIM_Base_Start_IT`
enables the interrupt, `TIM3_IRQHandler` calls `HAL_TIM_IRQHandler`,
and `HAL_TIM_PeriodElapsedCallback` increments `interrupt_count`.
Every 100 interrupts (nominally 100 ms) the firmware prints
`period_ms=1`, `interrupts=`, `report_delta_ms=` and
`elapsed_ms=` (from `HAL_GetTick`). Independent rewrite of the
local Hardware/Timer direction; no external hardware is needed.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| TIM3 | No GPIO pin (internal counter) | Interrupt only |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `tim-it ready` and then, every 100
interrupts, `interrupts=NNNNNN`, `report_delta_ms=NNNNNN` and
`elapsed_ms=NNNNNN`.

## 构建

```sh
cmake -S examples/stm32f4/tim-it -B build/tim-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/tim-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
observing the 100 ms report cadence on USART2 (PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 31). Hardware INCONCLUSIVE — on-board timer
interrupt behavior was not flashed or observed.
