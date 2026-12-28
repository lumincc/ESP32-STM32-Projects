# seven-segment — STM32F407 seven-segment display

## 目的

Display digits 0–9 on a single common-cathode seven-segment
display via GPIO, cycling one digit per second, reporting each
digit over UART.

## 原理

Seven segment pins are push-pull GPIO outputs. A lookup table
maps each digit to a segment mask (bit 0=a, 1=b, 2=c, 3=d,
4=e, 5=f, 6=g); `show_digit()` writes each segment pin from
the mask. Common-cathode logic: a pin at high lights its
segment. Results print over USART2 (PA2/PA3, 115200 8N1).
Independent rewrite; reference
DanielRajChristeen/STM32-7-Segment-Display-HAL-Coding-Method
(MIT) — the common-cathode assumption must be confirmed on
the display hardware.

## 接线

| Segment | Default pin | Configurable |
| --- | --- | --- |
| a | PA0 | Seven-segment display, 220–330Ω resistor |
| b | PA1 | Seven-segment display, 220–330Ω resistor |
| c | PA4 | Seven-segment display, 220–330Ω resistor |
| d | PA5 | Seven-segment display, 220–330Ω resistor |
| e | PA6 | Seven-segment display, 220–330Ω resistor |
| f | PA7 | Seven-segment display, 220–330Ω resistor |
| g | PA8 | Seven-segment display, 220–330Ω resistor |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `seven-segment ready`, then every
second prints the current digit byte and the display shows
0, 1, 2, ... 9, 0, ...

## 构建

```sh
cmake -S examples/stm32f4/seven-segment -B build/seven-segment \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/seven-segment
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
common-cathode seven-segment display and 220–330Ω resistors wired
to PA0, PA1, PA4–PA8.

## 状态

Build VERIFIED (Round 25). Hardware INCONCLUSIVE — display and
resistor availability were not confirmed and flashing/display were
not run.
