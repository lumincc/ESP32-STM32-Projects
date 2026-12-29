# automation — STM32F407 automation control demo

## 目的

Demonstrate a GPIO/timer state machine: TIM2 interrupts drive
PA5/PA1/PA0 through ON and OFF phases, with the state reported
over UART. No external hardware is needed.

## 原理

TIM2 runs at prescaler 83 (1 MHz) with period 9999 (~10 ms).
`HAL_TIM_PeriodElapsedCallback` counts ticks and switches output
pins every 100 ticks (~1 second): ON phase sets PA5 and PA1 and
clears PA0; OFF phase clears PA5 and PA1 and sets PA0. The main
loop prints the current `state=ON` or `state=OFF` over USART2
(PA2/PA3, 115200 8N1). Independent rewrite; reference the local
STM32 tutorial archive Hardware/Automation direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| Output 1 | PA5 | No external device needed |
| Output 2 | PA1 | No external device needed |
| Output 3 | PA0 | No external device needed |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `automation ready`, then alternates
`state=ON` and `state=OFF` every second, with PA5/PA1 high in
ON and PA0 high in OFF.

## 构建

```sh
cmake -S examples/stm32f4/automation -B build/automation \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/automation
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
checking PA0/PA1/PA5 transitions and the alternating state lines
on USART2.

## 状态

Build VERIFIED (Round 23). Hardware INCONCLUSIVE — on-board GPIO
behavior was not flashed or observed.

## 深度文档（Round 43）

### 原理与数据流

TIM2 (prescaler 83, period 9999) runs at a 1 MHz tick and
fires every about 10 ms. `HAL_TIM_PeriodElapsedCallback`
increments `tick_count` and derives the phase as
`(tick_count / 100U) % 2U`: phase 0 sets PA5 and PA1 high
and PA0 low (ON), phase 1 sets PA5 and PA1 low and PA0
high (OFF). The main loop prints `state=ON` or
`state=OFF` from the same phase formula every 500 ms.
The outputs are push-pull GPIO on PA0, PA1, and PA5,
reset at init. The state machine is a pure function of
the tick count — no sensor input, no hysteresis, and no
debounce. The 10 ms interrupt and the 500 ms print loop
run independently, so the printed state can be one phase
behind the actual pins for up to 10 ms.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| Output 1 | PA5 | push-pull | ON high |
| Output 2 | PA1 | push-pull | ON high |
| Output 3 | PA0 | push-pull | OFF high |
| TIM2 | No GPIO pin | internal counter | ~10 ms interrupt |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | None | on-board timer | prescaler 83, period 9999 |

### 关键参数与调优

- Cycle time: 100 ticks ON + 100 ticks OFF at 10 ms per
  tick = 2 s per cycle (1 s ON, 1 s OFF). Change the
  divisor (100) for a different duty cycle.
- `tick_count` is a 32-bit counter; at 100 Hz it wraps
  after about 497 days — not a practical concern.
- The phase formula `(tick_count / 100U) % 2U` is
  evaluated twice per print (once in the callback, once
  in the main loop) — both read the same volatile
  counter, so they agree within one interrupt.
- Outputs need driver stages for relays or motors; PA0,
  PA1, and PA5 drive LEDs and logic only.
- The state machine has no input — it is a timed
  oscillator, not a controller.

### 预期输出与故障排查

- Expected: `automation ready`, then `state=ON` and
  `state=OFF` alternating about every second, with the
  pins following the same phase.
- Pins stuck in one state: TIM2 interrupt not enabled or
  the `HAL_TIM_Base_Start_IT` call missing.
- Prints lag the pins by one phase: the main loop read
  `tick_count` just before an interrupt — expected, not
  a bug.
- Cycle period wrong: period 9999 at 1 MHz gives 10 ms;
  a different prescaler changes the tick rate.
- No `automation ready`: board not flashed or USART2
  not attached.
