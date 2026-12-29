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

## 深度文档（Round 44）

### 原理与数据流

The HD44780 is driven in 4-bit mode with RW tied to GND
(write-only). Data lines D4-D7 are PA0, PA1, PA4, PA5;
RS is PA6 and EN is PA7, all push-pull outputs. Each byte
goes out as two nibbles, high first, with an EN pulse and
1 ms delays around it. `lcd_init()` waits 40 ms, sends
0x03 three times with 5 ms delays, then 0x02 (4-bit mode),
then commands 0x28 (4-bit, 2 lines, 5x7), 0x0C (display
on, cursor off), 0x06 (entry increment, no shift), and
0x01 (clear). `main` writes `Hello STM32!` at address
0x80 (line 1) and `LCD 16x2 OK` at 0xC0 (line 2), then
prints `lcd16x2 ready` over USART2. There is no busy-flag
polling — timing delays stand in for it.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| D4 | PA0 | push-pull | data bit 0 |
| D5 | PA1 | push-pull | data bit 1 |
| D6 | PA4 | push-pull | data bit 2 |
| D7 | PA5 | push-pull | data bit 3 |
| RS | PA6 | push-pull | command/data select |
| EN | PA7 | push-pull | enable strobe |
| RW | GND | tied low | write-only |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | HD44780 | 4-bit parallel | 16x2 character LCD |

### 关键参数与调优

- Init order matters: the 0x03 x3 + 0x02 handshake moves
  the display from 8-bit to 4-bit mode; skipping it
  leaves the display in 8-bit mode and every byte is
  misread.
- Each command waits 2 ms (`lcd_command`) and each nibble
  waits 1 ms around the EN pulse; the clear command
  (0x01) needs about 1.5 ms — the 5 ms delay after it
  covers this.
- Address 0x80 = line 1 start, 0xC0 = line 2 start (DDRAM
  offsets 0x00 and 0x40). Writing past column 16 wraps
  to the hidden DDRAM, not the next line.
- RS high = data, RS low = command; swapping them writes
  commands as characters and leaves the display blank.
- The 5x7 font (0x28) matches standard modules; 0x20
  would select 4x10, which most 16x2 displays lack.

### 预期输出与故障排查

- Expected: `Hello STM32!` on line 1, `LCD 16x2 OK` on
  line 2, and `lcd16x2 ready` on UART.
- Blank display: EN pulse too short, RS polarity wrong,
  or the 4-bit handshake skipped — re-check the init.
- Garbled text: nibble order reversed (low first) or EN
  delay too short for the module's clock.
- Line 2 text on line 1: address 0xC0 not issued before
  the second string.
- No `lcd16x2 ready`: board not flashed or USART2 not
  attached.
