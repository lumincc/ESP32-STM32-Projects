# i2c — STM32F407 I2C1 scan

HAL example built with CMake and arm-none-eabi-gcc. See
`docs/decisions/lane-stm32.md` for build evidence.

## Pins

- PA6: I2C1 SCL, GPIO_AF4_I2C1, pull-up.
- PA7: I2C1 SDA, GPIO_AF4_I2C1, pull-up.
- PA2 / PA3: USART2 TX / RX, 115200 8N1.
- Scans 7-bit addresses 0x20-0x7F with `HAL_I2C_IsDeviceReady` and prints
  each found address; prints `none` if none respond.

## Build

```sh
cmake -S examples/stm32f4/i2c -B build/i2c \
  -DCMAKE_TOOLCHAIN_FILE=/home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-stm32/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake \
  -DSTM32_HAL_PATH=$HOME/stm32-hal/STM32CubeF4
cmake --build build/i2c
```

## Flash

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached.
