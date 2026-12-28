# adc — STM32F407 ADC1 CH4 PA4

HAL example built with CMake and arm-none-eabi-gcc. See
`docs/decisions/lane-stm32.md` for build evidence.

## Pins

- PA4: ADC1 channel 4, analog input.
- PA2 / PA3: USART2 TX / RX, 115200 8N1.
- Prints `adc=<raw> mv=<approx>` every 500 ms, assuming a 3.3 V reference
  (VDD_VALUE 3300).

## Build

```sh
cmake -S examples/stm32f4/adc -B build/adc \
  -DCMAKE_TOOLCHAIN_FILE=/home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-stm32/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake \
  -DSTM32_HAL_PATH=$HOME/stm32-hal/STM32CubeF4
cmake --build build/adc
```

## Flash

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached.
