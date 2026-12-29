# stepper — STM32F407 stepper motor driver

## 目的

Drive a 4-coil stepper motor with a TIM2 interrupt advancing a
4-phase sequence, reversing direction every 200 steps, and report
the step count over UART.

## 原理

PA0, PA1, PB0, and PB1 are push-pull outputs for the four coils. TIM2 runs at
prescaler 83 (1 MHz) with period 9999 (~100 Hz); each update
interrupt advances the phase `0001 → 0010 → 0100 → 1000` forward
or backward depending on the direction flag, which toggles every
200 steps. `HAL_TIM_PeriodElapsedCallback` applies the phase via
`HAL_GPIO_WritePin`. Results print over USART2 (PA2/PA3, 115200
8N1). Independent rewrite; reference the local STM32 tutorial
archive Hardware/Stepper_motor direction (F103 bare-metal to F4
HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| Coil 1 | PA0 | Stepper driver board coil input |
| Coil 2 | PA1 | Stepper driver board coil input |
| Coil 3 | PB0 | Stepper driver board coil input |
| Coil 4 | PB1 | Stepper driver board coil input |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `stepper ready`, then every 500 ms
prints `steps=NNNNNN`. The motor should rotate in one direction
for 200 steps, then reverse for 200 steps, repeatedly.

## 构建

```sh
cmake -S examples/stm32f4/stepper -B build/stepper \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/stepper
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
stepper motor and driver board wired to PA0, PA1, PB0, PB1 and
watch for alternating rotation.

## 状态

Build VERIFIED (Round 19). Hardware INCONCLUSIVE — stepper motor
and driver board availability were not confirmed and flashing was
not run.

## 深度文档（Round 42）

### 原理与数据流

The stepper uses a single-coil (wave-drive) sequence: each
TIM2 update interrupt (prescaler 83, period 9999 = about
100 Hz) advances `phase` by one (forward) or three (reverse,
i.e. -1 mod 4) and drives exactly one coil through
`apply_phase(1U << phase)`. Coils are PA0, PA1, PB0, PB1
(push-pull outputs, reset at init). `HAL_TIM_
PeriodElapsedCallback` increments `step_count` and flips
`direction` every 200 steps, so the motor runs 200 steps
forward, 200 reverse, and so on. The main loop only prints
`steps=NNNNNN` every 500 ms — the stepping itself is
entirely interrupt-driven. The coils were moved from PA0-PA3
to PA0, PA1, PB0, PB1 because PA2/PA3 belong to USART2.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| Coil 1 | PA0 | push-pull | wave-drive phase 0 |
| Coil 2 | PA1 | push-pull | wave-drive phase 1 |
| Coil 3 | PB0 | push-pull | wave-drive phase 2 |
| Coil 4 | PB1 | push-pull | wave-drive phase 3 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | 4-phase stepper | ULN2003 driver | TIM2 ~100 Hz |

### 关键参数与调优

- Step rate: TIM2 period 9999 at 1 MHz = about 100 steps/s
  (10 ms per step). Raise the rate by lowering the period,
  but single-coil drive stalls above roughly 200 steps/s
  on most 28BYJ-48 motors.
- Wave drive energizes one coil at a time (weakest torque);
  two-coil drive (e.g. `0x03, 0x06, 0x0C, 0x09`) doubles
  torque at the cost of more current.
- Direction reversal every 200 steps is a demo pattern, not
  a position controller — there is no homing or encoder.
- `step_count` is read in the main loop while the ISR
  writes it; the value may be one step stale in a print.
- Coils need a ULN2003 (or similar) driver between the GPIO
  and the motor; driving coils directly from PA/PB pins
  damages the MCU.

### 预期输出与故障排查

- Expected: `stepper ready`, then `steps=NNNNNN` every
  500 ms, incrementing by about 50 per print.
- Motor does not turn: ULN2003 wiring wrong, or the
  sequence phase order mismatched with the motor's coil
  order — swap two coil wires to reverse direction.
- Motor vibrates but does not step: rate too high for the
  supply voltage — lower the step rate.
- `steps=` frozen: TIM2 interrupt not enabled or the
  `HAL_TIM_Base_Start_IT` call missing.
- No `stepper ready`: board not flashed or USART2 not
  attached.
