# foc-hall — STM32F407 hall-sensor FOC

## 目的

Three-loop PID field-oriented control for a three-hall BLDC motor:
speed loop (20 kHz), current loop (1 kHz), and angle loop (200 Hz)
driving three PWM outputs.

## 原理

TIM1 channels 1-3 on PA8/PA9/PA10 (`GPIO_AF1_TIM1`) generate PWM
at 20 kHz (prescaler 83, period 4999). Hall inputs on PA0/PA1/PA2
are read as a 3-bit sector; three PID loops (speed, current, angle)
compute a duty, written to TIM1 CCR registers. TIM2 runs as a 1 kHz
base timer. Independent rewrite; reference JustQiLi (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| PWM U | PA8 | BLDC driver |
| PWM V | PA9 | BLDC driver |
| PWM W | PA10 | BLDC driver |
| Hall A | PA0 | BLDC hall sensor |
| Hall B | PA1 | BLDC hall sensor |
| Hall C | PA2 | BLDC hall sensor |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `foc ready`, then `foc done` after 100
control iterations. PWM outputs track the hall sector.

## 构建

```sh
cmake -S examples/stm32f4/foc-hall -B build/foc-hall \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/foc-hall
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with a YS-F4Pro
board and a three-hall BLDC motor.

## 状态

Build VERIFIED (Round 13). Hardware INCONCLUSIVE — YS-F4Pro board
and BLDC availability were not confirmed and flashing/motor control
were not run.

## 深度文档

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| PWM U | PA8 | `GPIO_AF1_TIM1` | TIM1 CH1 |
| PWM V | PA9 | `GPIO_AF1_TIM1` | TIM1 CH2 |
| PWM W | PA10 | `GPIO_AF1_TIM1` | TIM1 CH3 |
| Hall A | PA0 | input | 3-bit sector bit 2 |
| Hall B | PA1 | input | 3-bit sector bit 1 |
| Hall C | PA2 | input | 3-bit sector bit 0 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | status |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | status |

### 关键参数与调优

- TIM1: prescaler 83 (1 MHz), period 4999 -> 20 kHz PWM; initial duty 2500/5000.
- Speed loop: kp 1.0, ki 0.05, kd 0.01, clamp 0..5000.
- Current loop: kp 0.5, ki 0.02, kd 0.0, clamp -1000..1000.
- Angle loop: kp 1.0, ki 0.0, kd 0.05, clamp -3..3.
- TIM2: prescaler 83, period 9999 (1 kHz base timer).

### 故障排查

- No `foc ready`: board not flashed or USART2 not attached.
- PWM stuck at one duty: hall sector constant (motor stopped or hall wiring wrong).
- Duty saturating: PID clamps hit; raise speed-loop clamp or lower setpoint.

## 深度文档（Round 33）

### 原理与数据流

Three PWM channels (TIM1 CH1-CH3 on PA8/PA9/PA10, 20 kHz)
drive the U/V/W phases of a three-hall BLDC motor. Hall
inputs on PA0/PA1/PA2 are sampled as a 3-bit sector (bit 2 =
PA0, bit 1 = PA1, bit 0 = PA2); the sector selects the
commutation state. Three PID loops run at different rates:
speed at 20 kHz, current at 1 kHz (TIM2 base timer,
prescaler 83, period 9999), and angle at 200 Hz. Each loop
computes a duty and the result is written directly to the
TIM1 CCR registers. The firmware runs 100 control iterations
then prints `foc done`. This is a template: loop gains and
clamps are starting values, not tuned for a specific motor.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| PWM U | PA8 | `GPIO_AF1_TIM1` | TIM1 CH1, 20 kHz |
| PWM V | PA9 | `GPIO_AF1_TIM1` | TIM1 CH2, 20 kHz |
| PWM W | PA10 | `GPIO_AF1_TIM1` | TIM1 CH3, 20 kHz |
| Hall A | PA0 | input | sector bit 2 |
| Hall B | PA1 | input | sector bit 1 |
| Hall C | PA2 | input | sector bit 0 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | status |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | status |
| Device | 3-hall BLDC | PWM + hall | YS-F4Pro board |

### 关键参数与调优

- TIM1: prescaler 83 (1 MHz), period 4999 -> 20 kHz PWM;
  initial duty 2500/5000.
- Speed loop: kp 1.0, ki 0.05, kd 0.01, clamp 0..5000.
- Current loop: kp 0.5, ki 0.02, kd 0.0, clamp -1000..1000.
- Angle loop: kp 1.0, ki 0.0, kd 0.05, clamp -3..3.
- TIM2: prescaler 83, period 9999 (1 kHz base timer).
- Tune order: fix the hall sector mapping first, then speed
  loop, then current loop; raise clamps only after the motor
  spins stably at low setpoint.

### 预期输出与故障排查

- Expected: `foc ready`, then `foc done` after 100 iterations;
  PWM outputs track the hall sector.
- No `foc ready`: board not flashed or USART2 not attached.
- PWM stuck at one duty: hall sector constant — motor stopped
  or hall wiring wrong; check the 3-bit read.
- Duty saturating: PID clamps hit; raise the speed-loop clamp
  or lower the setpoint.
- Motor stalls at start: hall phase order wrong — reverse the
  sector bit mapping and re-test.

## 深度文档（Round 36）

### 原理与数据流

The control loop is a 100-iteration polling loop, not an
interrupt-driven cascade. `hall_sector()` reads PA0/PA1/PA2
as a 3-bit value `(a << 2) | (b << 1) | c`. Each iteration
feeds `measured = sector * 10` into three `pid_update()`
calls chained together: speed PID (setpoint 100.0) feeds
the current PID, whose output feeds the angle PID, whose
output scales a duty `2500 + angle_out * 100` (clamped to
5000) written by `set_pwm()`. `set_pwm()` writes CCR1 =
duty, CCR2 = 5000 - duty, CCR3 = duty / 2 directly through
the TIM1 instance registers. TIM1 runs PWM1 at 20 kHz
(prescaler 83, period 4999, initial pulse 2500 on all
channels). TIM2 (prescaler 83, period 9999, 1 kHz) starts
`HAL_TIM_Base_Start_IT`, but the base timer interrupt is
unused by the loop — the iteration pacing comes from
`HAL_Delay(10)`. After 100 iterations the firmware prints
`foc done` and idles. Gains and clamps are template
starting values, not tuned for a specific motor.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| PWM U | PA8 | `GPIO_AF1_TIM1` | TIM1 CH1, 20 kHz |
| PWM V | PA9 | `GPIO_AF1_TIM1` | TIM1 CH2, 20 kHz |
| PWM W | PA10 | `GPIO_AF1_TIM1` | TIM1 CH3, 20 kHz |
| Hall A | PA0 | input | sector bit 2 |
| Hall B | PA1 | input | sector bit 1 |
| Hall C | PA2 | input | sector bit 0 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | status |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | status |
| Device | 3-hall BLDC | PWM + hall | YS-F4Pro board |

### 关键参数与调优

- `pid_update()` has no anti-windup: the integral accumulates
  unconditionally, so long saturation winds the integral up.
  Add conditional integration before production use.
- The chained PIDs use the previous loop's output as the
  next setpoint, with `measured` reused at every stage —
  a simplification, not a true cascaded control structure.
- Duty mapping is fixed: CCR1 = duty, CCR2 = 5000 - duty,
  CCR3 = duty / 2. The sector value does not select a
  commutation table; it only shifts the measurement.
- Speed loop: kp 1.0, ki 0.05, kd 0.01, clamp 0..5000.
  Current loop: kp 0.5, ki 0.02, kd 0.0, clamp -1000..1000.
  Angle loop: kp 1.0, ki 0.0, kd 0.05, clamp -3..3.
- TIM2 is started but its callback does nothing; the 100
  iterations run at about 10 ms per iteration from
  `HAL_Delay(10)`.

### 预期输出与故障排查

- Expected: `foc ready`, then `foc done` after 100
  iterations; PWM outputs track the hall sector.
- No `foc ready`: board not flashed or USART2 not attached.
- PWM stuck at one duty: hall sector constant — motor
  stopped or hall wiring wrong; verify the 3-bit read.
- Duty saturating at 5000: speed-loop clamp hit or integral
  windup; lower the setpoint before raising the clamp.
- `foc done` but no motion: the duty mapping does not
  commutate phases by sector — expected for this template;
  add a sector-to-phase table for real FOC.
