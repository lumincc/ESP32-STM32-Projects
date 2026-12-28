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
