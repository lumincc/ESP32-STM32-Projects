# spi — STM32F407 SPI1 self-test

HAL example built with CMake and arm-none-eabi-gcc. See
`docs/decisions/lane-stm32.md` for build evidence.

## Pins

- PA7: SPI1 MOSI, GPIO_AF5_SPI1.
- PA6: SPI1 MISO, GPIO_AF5_SPI1.
- PA5: SPI1 SCK, GPIO_AF5_SPI1.
- PA4: CS, push-pull output (hardware NSS also enabled).
- PA2 / PA3: USART2 TX / RX, 115200 8N1.

## Self-test

Master mode, 8-bit, CPOL low, CPHA 1-edge, prescaler 16, MSB first.
Transmits `DE AD BE EF` and prints the HAL status and first received
byte over UART. With no device attached the received byte is bus
state only; the self-test result is INCONCLUSIVE until a device is
attached and observed.

## Build

```sh
cmake -S examples/stm32f4/spi -B build/spi \
  -DCMAKE_TOOLCHAIN_FILE=/home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-stm32/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake \
  -DSTM32_HAL_PATH=$HOME/stm32-hal/STM32CubeF4
cmake --build build/spi
```

## Flash

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached.
