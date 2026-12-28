# timer — STM32F407 timer period/count

## 目的

Count one-second timer interrupts on TIM2 and report the tick
count and elapsed milliseconds over UART, using only on-board
hardware.

## 原理

TIM2 runs at prescaler 83 (1 MHz) with period 999999 (1 second).
Each update interrupt routes through `TIM2_IRQHandler` to
`HAL_TIM_IRQHandler`, and `HAL_TIM_PeriodElapsedCallback`
increments a counter and prints `tick` plus `elapsed_ms` from
`HAL_GetTick()` over USART2 (PA2/PA3, 115200 8N1). Independent
rewrite; reference the local STM32 tutorial archive
Hardware/Timer direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

No external hardware is needed; the timer is on-board.

## 预期行为

After flashing, UART prints `timer ready`, then every second
prints `tick=NNNNNN` and `elapsed_ms=NNNNNN`, with elapsed_ms
growing by roughly 1000 per tick.

## 构建

```sh
cmake -S examples/stm32f4/timer -B build/timer \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/timer
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
checking one tick per second on USART2.

## 状态

Build VERIFIED (Round 22). Hardware INCONCLUSIVE — on-board
timer behavior was not flashed or observed.
