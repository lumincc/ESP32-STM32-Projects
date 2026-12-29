# l293d-motor — STM32F407 L293D DC motor control

## 目的

Drive a DC motor through an L293D driver: IN1/IN2 set direction,
EN1 PWM sets speed, cycling forward and reverse at increasing
duty.

## 原理

PA12 is IN1 and PA11 is IN2 (push-pull GPIO). Forward sets
IN1 high and IN2 low; reverse sets IN1 low and IN2 high.
PA5 is `GPIO_AF1_TIM2` channel 1, a 10 kHz PWM on EN1
(prescaler 83, period 99). The main loop steps duty 0, 25, 50,
75, 100 percent, alternating one second forward and one second
reverse, reporting each step over USART2 (PA2/PA3, 115200 8N1).
Independent rewrite; reference
DanielRajChristeen/STM32-DC-motor-L293D-Interfacing-HAL-Coding
(MIT) — pins were rechecked against this board's UART and
timer assignments.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| L293D IN1 | PA12 | L293D driver input |
| L293D IN2 | PA11 | L293D driver input |
| L293D EN1 (PWM) | PA5 | L293D enable, TIM2 channel 1 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

The L293D needs an external motor supply; do not power the
motor from the STM32 board.

## 预期行为

After flashing, UART prints `l293d-motor ready`, then alternates
`forward duty_pct=NNNNN` and `reverse duty_pct=NNNNN` each
second, with duty stepping 0, 25, 50, 75, 100, 0, ...

## 构建

```sh
cmake -S examples/stm32f4/l293d-motor -B build/l293d-motor \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/l293d-motor
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
L293D, DC motor, and external supply wired to PA11, PA12, PA5.

## 状态

Build VERIFIED (Round 25). Hardware INCONCLUSIVE — L293D, DC
motor, and external supply availability were not confirmed and
flashing/rotation were not run.

## 深度文档（Round 44）

### 原理与数据流

The L293D drives one motor channel: IN1 on PA11 and IN2 on
PA12 are push-pull GPIO direction inputs, and EN1 on PA5
is a 10 kHz PWM output (TIM2 CH1, `GPIO_AF1_TIM2`,
prescaler 83 = 1 MHz tick, period 99, PWM1, initial pulse
0). `set_direction(forward)` sets IN2 high / IN1 low for
forward and IN1 high / IN2 low for reverse; `set_duty(pct)`
clamps to `pct % 101` and writes the compare as
`__HAL_TIM_SET_COMPARE(..., duty_pct)` — period 99 means a
compare of 100 is full scale, so the formula maps 0-100%
onto 0-100 counts. The main loop alternates 1 s forward /
1 s reverse at the current level, printing `forward
duty_pct=` / `reverse duty_pct=`, then steps the level
0, 25, 50, 75, 100, 24, 49, 74, 99 (adding 25 modulo 101,
so the cycle drifts after the first pass). Both direction
pins are never low together in the demo — the motor never
brakes or coasts; it always has a direction applied.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| IN1 | PA11 | push-pull | direction input |
| IN2 | PA12 | push-pull | direction input |
| EN1 | PA5 | `GPIO_AF1_TIM2` | TIM2 CH1, 10 kHz PWM |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | L293D | H-bridge | one motor channel |

### 关键参数与调优

- PWM period 99 at 1 MHz = 10 kHz; the duty formula
  `duty_pct` (not `duty_pct * 100 / 100`) assumes compare
  100 = full scale. Changing the period requires
  rescaling the compare.
- `set_duty` wraps with `% 101`, so 100% is reachable and
  101 wraps to 0; values above 100 are never held.
- Direction reversal is a 1 s / 1 s square wave with no
  dead time — the H-bridge switches direction under load,
  which stresses the driver. Insert a brake interval
  (both inputs low) for real motors.
- The L293D needs a separate motor supply (VS) and a
  heatsink; the GPIO pins drive logic only.
- Current limiting is absent — a stalled motor draws
  whatever the supply allows.

### 预期输出与故障排查

- Expected: `l293d-motor ready`, then `forward
  duty_pct=` / `reverse duty_pct=` alternating every
  second, duty stepping up by 25.
- Motor does not turn: L293D VS supply missing, EN1 PWM
  not reaching the enable pin, or IN1/IN2 swapped.
- Motor turns one way only: `set_direction` polarity
  inverted for the motor's wiring — swap IN1/IN2.
- Speed does not track duty: compare formula wrong for
  the period, or the motor's stall torque exceeds the
  L293D's current limit.
- No `l293d-motor ready`: board not flashed or USART2
  not attached.
