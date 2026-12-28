# blink — STM32F407 GPIO PA5

Skeleton only. The local toolchain probe found no `arm-none-eabi-gcc`, no
generic `openocd`, no `st-flash`, and no STM32Cube/HAL SDK, so this example
was not built. See `docs/decisions/lane-stm32.md`.

## Pin

- PA5: LED output, toggled every 500 ms.

## Build (once toolchain is installed)

```sh
cmake -S examples/stm32f4/blink -B build/blink \
  -DCMAKE_TOOLCHAIN_FILE=<arm-none-eabi toolchain file> \
  -DSTM32_HAL_PATH=<path to STM32Cube HAL checkout>
cmake --build build/blink
```

## Flash

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `st-flash` or `openocd` once installed.
