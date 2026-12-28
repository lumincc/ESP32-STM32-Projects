# ili9163c — STM32F407 SPI color display

## 目的

Drive an ILI9163C 320x240 color display over SPI1 with a complete
project template.

## 原理

PA7/PA5 are `GPIO_AF5_SPI1` pins; PA4 is software CS, PA9 is DC,
and PC7 is RESET. `HAL_SPI_Init()` sets SPI1 to prescaler 2
(42 Mbps), CPOL low, CPHA 1-edge, software NSS. Init: sleep off,
power control, column/row addresses 0..319 / 0..239, pixel format
0x55 (RGB 16-bit), display on. `lcd_fill` writes a 320x32 RGB565
strip with command 0x2C. Independent rewrite; reference the ST7789
direction family.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SPI1 MOSI | PA7 | ILI9163C module |
| SPI1 SCK | PA5 | ILI9163C module |
| CS | PA4 | ILI9163C module |
| DC | PA9 | ILI9163C module |
| RESET | PC7 | ILI9163C module |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ili9163c ready` and the display fills
white then black (one second each).

## 构建

```sh
cmake -S examples/stm32f4/ili9163c -B build/ili9163c \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ili9163c
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify the white/black
fills on the ILI9163C module.

## 状态

Build VERIFIED (Round 14). Hardware INCONCLUSIVE — ILI9163C module
availability was not confirmed and flashing/rendering were not run.
