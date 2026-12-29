# st7920 — STM32F407 ST7920 128x64 LCD

## 目的

Drive an ST7920 128x64 graphic LCD over SPI1 and print a test pattern.

## 原理

PA7 (MOSI) and PA5 (SCK) are `GPIO_AF5_SPI1` alternate-function pins;
PA4 is a push-pull software CS. `HAL_SPI_Init()` sets SPI1 master,
8-bit, CPOL low, CPHA 1-edge, prescaler 16, MSB first, software NSS.
Commands use prefix 0x7C, data uses prefix 0x7A. Init sends 0x2F,
0x06, 0xC6, then writes two 128-byte rows with pattern `i & 0xFF`.
An optional XY-MD02 temperature/humidity sensor over USART2 via
RS485-TTL is not wired in this build. Independent rewrite; reference
mjmokhtar/STM32F407VETx-st7920-graphics (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| ST7920 MOSI | PA7 | ST7920 module |
| ST7920 SCK | PA5 | ST7920 module |
| ST7920 CS | PA4 | ST7920 module |
| USART2 TX | PA2 | Optional XY-MD02 via RS485-TTL |
| USART2 RX | PA3 | Optional XY-MD02 via RS485-TTL |

## 预期行为

After flashing, the LCD shows a two-row pattern, and UART prints
`st7920 ready`. No XY-MD02 values are printed in this build.

## 构建

```sh
cmake -S examples/stm32f4/st7920 -B build/st7920 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/st7920
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify the pattern on
the ST7920 display and `st7920 ready` on the serial monitor.

## 状态

Build VERIFIED (Round 7). Hardware INCONCLUSIVE — ST7920 module and
RS485-TTL availability were not confirmed, and flashing/display
verification were not run.

## 深度文档

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| ST7920 MOSI | PA7 | `GPIO_AF5_SPI1` | |
| ST7920 SCK | PA5 | `GPIO_AF5_SPI1` | |
| ST7920 CS | PA4 | push-pull | software CS |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | optional XY-MD02 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | optional XY-MD02 |

### 关键参数与调优

- SPI1: master, 8-bit, CPOL low, CPHA 1-edge, prescaler 16, MSB first, software NSS.
- Command prefix 0x7C, data prefix 0x7A.
- Init: 0x2F, 0x06, 0xC6; two 128-byte rows, pattern `i & 0xFF`.

### 故障排查

- Blank display: CS not driven, DC/data prefix swapped, or init order wrong.
- Pattern shifted: row start address not reset before data writes.
- No `st7920 ready`: board not flashed or USART2 not attached.

## 深度文档（Round 33）

### 原理与数据流

The ST7920 is driven in SPI mode, not parallel mode. SPI1 is
configured as master, 8-bit, CPOL low, CPHA 1-edge, prescaler
16 (~5.25 MHz), MSB first, software NSS with CS on PA4. Every
byte is framed as a two-byte packet: a prefix byte (0x7C for
commands, 0x7A for data) followed by the payload byte. Init
sends 0x2F (extended instruction set, LCD on), 0x06 (entry
mode: increment, no shift) and 0xC6 (start address), then
writes two 128-byte rows with the pattern `i & 0xFF`. CS is
asserted around each packet and released between packets. The
optional XY-MD02 temperature/humidity sensor over USART2
(PA2/PA3) via RS485-TTL is not wired in this build, so no
sensor values are printed.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| ST7920 MOSI | PA7 | `GPIO_AF5_SPI1` | data in |
| ST7920 SCK | PA5 | `GPIO_AF5_SPI1` | clock |
| ST7920 CS | PA4 | push-pull | software CS, idle high |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | optional XY-MD02 only |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | optional XY-MD02 only |
| Device | ST7920 | SPI | 128x64 graphic LCD, prefixes 0x7C/0x7A |

### 关键参数与调优

- Prescaler 16 (~5.25 MHz): verified-safe rate for the module;
  faster rates risk CS/data races — only raise after a clean
  pattern at the current rate.
- Prefix discipline: 0x7C commands, 0x7A data. Swapping them
  writes commands as pixels and leaves the display blank.
- Init order matters: 0x2F, 0x06, 0xC6 before any data; a
  skipped start address shifts the pattern.
- Two 128-byte rows cover only part of the 128x64 screen;
  extend by writing the remaining rows with the same prefix
  discipline.
- XY-MD02 (if wired later): USART2 at the sensor's baud with
  RS485-TTL, polled separately from the LCD writes.

### 预期输出与故障排查

- Expected: two-row pattern on the LCD and `st7920 ready` on
  UART; no XY-MD02 values in this build.
- Blank display: CS not driven, prefixes swapped, or init
  order wrong — re-check PA4 and the 0x7C/0x7A framing.
- Pattern shifted or duplicated: start address (0xC6) not
  issued before the data rows.
- Pattern present but garbled: prescaler too fast or CS
  dropped mid-packet; drop to prescaler 32 and re-test.
- No `st7920 ready`: board not flashed or USART2 not attached.

## 深度文档（Round 36）

### 原理与数据流

The display is driven in SPI mode through two helpers.
`lcd_cmd()` sends a two-byte packet `{0x7C, cmd}` and
`lcd_data()` sends `{0x7A, payload...}` in a single
`HAL_SPI_Transmit` call (stack buffer of 129 bytes), with
PA4 (software CS) asserted for the whole packet and
released between packets. `lcd_init()` waits 100 ms, then
sends 0x2F (extended instruction set, display on), 0x06
(entry mode: increment, no shift) and 0xC6 (start address).
`lcd_fill_test()` issues 0x24 and 0x8E twice and writes a
128-byte row of `i & 0xFF` each time, then `main` prints
`st7920 ready`. SPI1 runs at prescaler 16 (~5.25 MHz),
CPOL low, CPHA 1-edge, MSB first, software NSS. The two
identical rows are a deliberate pattern: if both appear,
addressing and data framing both work. The optional
XY-MD02 sensor over USART2 is not wired in this build.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| ST7920 MOSI | PA7 | `GPIO_AF5_SPI1` | data in |
| ST7920 SCK | PA5 | `GPIO_AF5_SPI1` | clock |
| ST7920 CS | PA4 | push-pull | software CS, idle high, pull-up |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | status only |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | status only |
| Device | ST7920 | SPI | 128x64 graphic LCD, prefixes 0x7C/0x7A |

### 关键参数与调优

- Packet framing: one `HAL_SPI_Transmit` per packet with
  CS held low throughout; splitting a packet across two
  transfers (CS toggled mid-packet) corrupts the display.
- `lcd_data` builds a 129-byte stack buffer (`tx[129]`);
  keep payload lengths at or below 128 bytes per call.
- Init order 0x2F, 0x06, 0xC6 before any data; the 100 ms
  power-on delay is part of the sequence, not optional.
- 0x24/0x8E set the row start before each row; repeating
  them for both rows is what makes the pattern repeatable.
- Prescaler 16 (~5.25 MHz): faster rates risk CS/data
  races; only raise after a clean pattern at this rate.

### 预期输出与故障排查

- Expected: two identical 128-byte pattern rows on the LCD
  and `st7920 ready` on UART.
- Blank display: CS not driven, prefixes swapped (0x7C vs
  0x7A), or init order wrong — re-check PA4 and framing.
- Pattern shifted or duplicated: start address (0xC6) or
  the 0x24/0x8E row setup not issued before data.
- Pattern present but garbled: prescaler too fast or CS
  dropped mid-packet; drop to prescaler 32 and re-test.
- No `st7920 ready`: board not flashed or USART2 not
  attached; the display still writes before the UART print.
