# uart-echo — STM32F407 USART2

Skeleton only. The local toolchain probe found no `arm-none-eabi-gcc`, no
generic `openocd`, no `st-flash`, and no STM32Cube/HAL SDK, so this example
was not built. See `docs/decisions/lane-stm32.md`.

## Pins

- PA2: USART2 TX
- PA3: USART2 RX
- 115200 baud, 8N1, blocking single-byte echo.

## Build (once toolchain is installed)

```sh
cmake -S examples/stm32f4/uart-echo -B build/uart-echo \
  -DCMAKE_TOOLCHAIN_FILE=<arm-none-eabi toolchain file> \
  -DSTM32_HAL_PATH=<path to STM32Cube HAL checkout>
cmake --build build/uart-echo
```

## Flash

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `st-flash` or `openocd` once installed.
