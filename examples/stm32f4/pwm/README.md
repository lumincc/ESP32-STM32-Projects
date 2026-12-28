# pwm — STM32F407 TIM2 CH2 PA1

HAL example built with CMake and arm-none-eabi-gcc. See
`docs/decisions/lane-stm32.md` for build evidence.

## Pin

- PA1: TIM2 channel 2 PWM, GPIO_AF1_TIM2, push-pull.
- Prescaler 15, period 999, pulse 500 (about 50% duty at the reset
  clock). PWM1, high polarity.

## Build

```sh
cmake -S examples/stm32f4/pwm -B build/pwm \
  -DCMAKE_TOOLCHAIN_FILE=/home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-stm32/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake \
  -DSTM32_HAL_PATH=$HOME/stm32-hal/STM32CubeF4
cmake --build build/pwm
```

## Flash

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached.
