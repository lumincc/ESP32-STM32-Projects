# gpio-interrupt — STM32F407 PA0 EXTI

HAL example built with CMake and arm-none-eabi-gcc. See
`docs/decisions/lane-stm32.md` for build evidence.

## Pins

- PA0: button input, pull-up, EXTI falling-edge interrupt (EXTI0).
- PA2 / PA3: USART2 TX / RX, 115200 8N1.
- On each trigger, UART prints `interrupt PA0`.

## Build

```sh
cmake -S examples/stm32f4/gpio-interrupt -B build/gpio-interrupt \
  -DCMAKE_TOOLCHAIN_FILE=/home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-stm32/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake \
  -DSTM32_HAL_PATH=$HOME/stm32-hal/STM32CubeF4
cmake --build build/gpio-interrupt
```

## Flash

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached.
