# tim — STM32F407 TIM2 1 Hz interrupt

HAL example built with CMake and arm-none-eabi-gcc. See
`docs/decisions/lane-stm32.md` for build evidence.

## Pins

- PA2 / PA3: USART2 TX / RX, 115200 8N1.
- No output pin: TIM2 base timer only.

## Timer

- Prescaler 15, period 999999, up counter. At the reset clock (16 MHz HSI
  through the default prescaler) this is about 1 Hz. The update interrupt
  prints `tick=XXXX` over UART.

## Build

```sh
cmake -S examples/stm32f4/tim -B build/tim \
  -DCMAKE_TOOLCHAIN_FILE=/home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-stm32/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake \
  -DSTM32_HAL_PATH=$HOME/stm32-hal/STM32CubeF4
cmake --build build/tim
```

## Flash

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached.
