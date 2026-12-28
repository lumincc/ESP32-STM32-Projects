# st7789-video — STM32F407 ST7789 + SD FATFS playback

## 目的

Play raw RGB565 frames from a FATFS-formatted SD card onto an ST7789
128x128 display.

## 原理

SPI1 (PA7/PA5, `GPIO_AF5_SPI1`, prescaler 2, CPOL low, CPHA 1-edge)
drives the ST7789 with DC on PA9, RESET on PC7, and CS on PB6.
SPI2 (PB13/PB15/PB14, `GPIO_AF5_SPI2`) drives the SD card with CS on
PB1. `diskio.c` implements SD card init (CMD0/CMD8/CMD55/CMD41/CMD2/
CMD3/CMD16) and 512-byte sector reads, backing FatFs (`ff.c` with
local `ffconf.h`). `VIDEO.BIN` is read in 128x64 frame chunks
(64*128 bytes, RGB565) and written via command 0x2C at ~40 ms per
frame. Display init: sleep off, power control, column/row addresses
0..127, pixel format 0x55 (RGB 16-bit), display on. Independent
rewrite; reference cmd05/ST7735-VideoPlayback-STM32 (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SPI1 MOSI | PA7 | ST7789 module |
| SPI1 SCK | PA5 | ST7789 module |
| DC | PA9 | ST7789 module |
| RESET | PC7 | ST7789 module |
| CS | PB6 | ST7789 module |
| SPI2 MOSI | PB13 | SD card module |
| SPI2 SCK | PB15 | SD card module |
| SPI2 MISO | PB14 | SD card module |
| SD CS | PB1 | SD card module |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `st7789 ready`, `mounted`, `playing`, then
`frames done`. The display plays `VIDEO.BIN` frames in sequence.

## 构建

```sh
cmake -S examples/stm32f4/st7789-video -B build/st7789-video \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/st7789-video
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver, CMSIS device, and FatFs submodules must be initialized.
The SDK's stub `diskio.c` is not linked; the local `diskio.c` provides
the SD driver.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with an ST7789
module and an SD card containing `VIDEO.BIN` (128x64 RGB565 frames).

## 状态

Build VERIFIED (Round 10). Hardware INCONCLUSIVE — ST7789 and SD card
availability were not confirmed and flashing/playback were not run.
