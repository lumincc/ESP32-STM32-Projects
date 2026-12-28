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
