# st7789-spi — STM32F407 SPI color display

## 目的

Drive an ST7789 240x240 color display over SPI1 with a full main
project template.

## 原理

PA7/PA5 are `GPIO_AF5_SPI1` pins; PA4 is software CS, PA9 is DC,
and PC7 is RESET. `HAL_SPI_Init()` sets SPI1 to prescaler 2
(42 Mbps), CPOL low, CPHA 1-edge, software NSS. Init: sleep off,
power control, column/row addresses 0..239, pixel format 0x55
(RGB 16-bit), display on. `lcd_fill` writes a 240x64 RGB565 strip
with command 0x2C. Independent rewrite; reference
dftrretedd/st7789-stm32 (MIT, driver collection without main.c).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SPI1 MOSI | PA7 | ST7789 240x240 module |
| SPI1 SCK | PA5 | ST7789 240x240 module |
| CS | PA4 | ST7789 240x240 module |
| DC | PA9 | ST7789 240x240 module |
| RESET | PC7 | ST7789 240x240 module |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `st7789 ready` and the display fills
white then black (one second each).

## 构建

```sh
cmake -S examples/stm32f4/st7789-spi -B build/st7789-spi \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/st7789-spi
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify the white/black
fills on the ST7789 module.

## 状态

Build VERIFIED (Round 13). Hardware INCONCLUSIVE — ST7789 240x240
module availability was not confirmed and flashing/rendering were not run.
