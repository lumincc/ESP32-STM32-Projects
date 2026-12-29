# fan — STM32F407 fan PWM speed control

## 目的

Drive a fan with TIM2 PWM on PA0, stepping the duty cycle through
0, 25, 50, 75, and 100 percent, and report each duty over UART.

## 原理

PA0 is `GPIO_AF1_TIM2` channel 1. TIM2 runs at prescaler 83
(1 MHz) with period 49 (20 kHz PWM). The main loop steps the
duty in 25-percent increments every 500 ms and writes the compare
register with `__HAL_TIM_SET_COMPARE`, so the fan speed follows
the duty. Results print over USART2 (PA2/PA3, 115200 8N1).
Independent rewrite; reference the local STM32 tutorial archive
Hardware/fan direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| TIM2 channel 1 PWM (fan control) | PA0 | Fan module PWM input |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `fan ready`, then every 500 ms prints
`duty_pct=NNNNN` cycling 0, 25, 50, 75, 100, 0, ... The fan
should speed up and slow down in step with the printed duty.

## 构建

```sh
cmake -S examples/stm32f4/fan -B build/fan \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/fan
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
fan wired to PA0 and watch speed change with the printed duty.

## 状态

Build VERIFIED (Round 19). Hardware INCONCLUSIVE — fan availability
was not confirmed and flashing/speed control were not run.

## 深度文档（Round 42）

### 原理与数据流

PA0 is a 20 kHz PWM output (TIM2 CH1, `GPIO_AF1_TIM2`,
prescaler 83 = 1 MHz tick, period 49 = 20 kHz, PWM1,
initial pulse 0). `set_duty(pct)` clamps the input to
`pct % 101` and writes the compare register as
`__HAL_TIM_SET_COMPARE(..., (duty_pct * 50U) / 100U)` —
period 49 means a compare of 50 is full scale, so the
formula maps 0-100% onto 0-50 counts. The main loop
cycles `level` through 0, 25, 50, 75, 100, 24, 49, 74, 99
(adding 25 modulo 101, so the cycle is not a clean
0/25/50/75/100 ramp after the first pass), prints
`duty_pct=` every 500 ms. The PWM starts at 0% duty, so
the fan is off until the first `set_duty` call.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| Fan PWM | PA0 | `GPIO_AF1_TIM2` | TIM2 CH1, 20 kHz |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | DC fan | PWM speed control | 20 kHz PWM |

### 关键参数与调优

- Frequency 20 kHz: above audible range, standard for DC
  fans. Changing the period changes both frequency and
  the duty formula — the `* 50 / 100` mapping assumes
  period 49 (compare 50 = 100%).
- `set_duty` wraps with `% 101`, so 100% is reachable and
  101 wraps to 0; values above 100 are never held.
- The level cycle `level = (level + 25) % 101` visits
  0, 25, 50, 75, 100, then 24, 49, 74, 99, 23, ... — a
  drift that only looks like a 25% staircase for the
  first five prints.
- PWM1 with high polarity: compare < counter = low output
  for the first part of the period; duty is the fraction
  of time the pin is high.
- The fan needs a MOSFET or transistor stage; PA0 alone
  cannot drive a fan motor.

### 预期输出与故障排查

- Expected: `fan ready`, then `duty_pct=` cycling through
  0, 25, 50, 75, 100 every 500 ms (then drifting by one).
- Fan does not spin at any duty: driver stage missing or
  PWM pin not reaching the MOSFET gate.
- Fan speed does not track duty: compare formula wrong
  for the period, or the fan's minimum start duty is
  above the first steps.
- PWM audible whine: period changed away from 20 kHz
  without updating the duty formula.
- No `fan ready`: board not flashed or USART2 not
  attached.
