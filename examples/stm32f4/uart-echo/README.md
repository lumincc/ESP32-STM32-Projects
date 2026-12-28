# uart-echo — STM32F407 USART2

HAL example built with CMake and arm-none-eabi-gcc. See
`docs/decisions/lane-stm32.md` for build evidence.

## Pins

- PA2: USART2 TX
- PA3: USART2 RX
- 115200 baud, 8N1, blocking single-byte echo.

## Build

```sh
cmake -S examples/stm32f4/uart-echo -B build/uart-echo \
  -DCMAKE_TOOLCHAIN_FILE=/home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-stm32/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake \
  -DSTM32_HAL_PATH=/home/lumin/stm32-hal/STM32CubeF4
cmake --build build/uart-echo
```

`STM32_HAL_PATH` points at a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## Flash

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` (installed) once a board is attached.
