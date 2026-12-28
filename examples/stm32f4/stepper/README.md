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
