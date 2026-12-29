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

## 深度文档（Round 43）

### 原理与数据流

TIM2 (prescaler 83, period 999999) runs at a 1 MHz tick
and fires a 1-second update interrupt. `TIM2_IRQHandler`
calls `HAL_TIM_IRQHandler`, and
`HAL_TIM_PeriodElapsedCallback` increments `tick_count`
and prints `tick=NNNNNN` plus `elapsed_ms=NNNNNN` from
`HAL_GetTick() - start_tick`. The main loop only idles
with `HAL_Delay(100)` — all reporting is interrupt-driven.
`start_tick` is captured in `tim_init()` after the
interrupt is enabled, so `elapsed_ms` measures time since
timer start, not since boot. The two printed values are
independent: `tick_count` counts timer interrupts, while
`elapsed_ms` counts SysTick milliseconds.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| TIM2 | No GPIO pin | internal counter | 1 s interrupt |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | None | on-board timer | prescaler 83, period 999999 |

### 关键参数与调优

- Period 999999 at 1 MHz = 1 s. Change the period for a
  different cadence, but keep prescaler 83 so the tick
  stays 1 µs.
- `tick_count` is a 32-bit counter read in the callback
  only — no race with the main loop because the main
  loop never touches it.
- `elapsed_ms` drifts from `tick_count * 1000` by up to
  one SysTick period (1 ms) because the two clocks are
  independent.
- The callback prints with a blocking `HAL_UART_Transmit`
  from interrupt context; at 1 Hz this is harmless, but
  raising the rate above about 10 Hz starves the main
  loop.
- NVIC priority 2/0 for TIM2 — raise only if a higher-
  priority interrupt must preempt the print.

### 预期输出与故障排查

- Expected: `timer ready`, then `tick=NNNNNN` and
  `elapsed_ms=NNNNNN` every second.
- No prints: TIM2 interrupt not enabled or the
  `HAL_TIM_Base_Start_IT` call missing.
- `tick` increments but `elapsed_ms` frozen: SysTick
  disabled — check `HAL_Init` and `TICK_INT_PRIORITY`.
- Prints arrive twice as fast as expected: period set to
  499999 (0.5 s) by accident.
- No `timer ready`: board not flashed or USART2 not
  attached.
