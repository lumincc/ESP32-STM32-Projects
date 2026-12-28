# lcd16x2 — STM32F407 16x2 LCD (HD44780, 4-bit)

## 目的

Drive a 16x2 HD44780 LCD in 4-bit mode, showing two text
lines, with RW wired to GND (write-only).

## 原理

D4–D7 and RS/EN are push-pull GPIO outputs. Each byte is
sent as two nibbles with an EN pulse; RS low selects
commands, RS high selects data. Initialization issues the
0x03 reset sequence, then 0x28 (4-bit, 2 lines, 5x7),
0x0C (display on), 0x06 (increment entry), and 0x01
(clear). Line 1 (`Hello STM32!`) and line 2 (`LCD 16x2 OK`)
are written at addresses 0x80 and 0xC0. Status prints
over USART2 (PA2/PA3, 115200 8N1). Independent rewrite;
reference
DanielRajChristeen/STM32-16x2-LCD-Interfacing-HAL-Coding-Method
(MIT) — GPIO mapping was rechecked against this board's
UART pins.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| LCD D4 | PA0 | HD44780 data bus |
| LCD D5 | PA1 | HD44780 data bus |
| LCD D6 | PA4 | HD44780 data bus |
| LCD D7 | PA5 | HD44780 data bus |
| LCD RS | PA6 | Command/data select |
| LCD EN | PA7 | Enable strobe |
| LCD RW | GND | Write-only |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

Contrast uses a 10kΩ potentiometer on the LCD V0 pin.

## 预期行为

After flashing, the LCD shows `Hello STM32!` on line 1 and
`LCD 16x2 OK` on line 2, and UART prints `lcd16x2 ready`.

## 构建

```sh
cmake -S examples/stm32f4/lcd16x2 -B build/lcd16x2 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/lcd16x2
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
16x2 LCD and 10kΩ contrast potentiometer wired as above.

## 状态

Build VERIFIED (Round 25). Hardware INCONCLUSIVE — LCD and
potentiometer availability were not confirmed and flashing/
display were not run.
