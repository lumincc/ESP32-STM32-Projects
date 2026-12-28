# blink — STM32F407 GPIO PA5

HAL example built with CMake and arm-none-eabi-gcc. See
`docs/decisions/lane-stm32.md` for build evidence.

## Pin

- PA5: LED output, toggled every 500 ms.

## Build

```sh
cmake -S examples/stm32f4/blink -B build/blink \
  -DCMAKE_TOOLCHAIN_FILE=/home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-stm32/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake \
  -DSTM32_HAL_PATH=/home/lumin/stm32-hal/STM32CubeF4
cmake --build build/blink
```

`STM32_HAL_PATH` points at a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## Flash

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` (installed) once a board is attached.
