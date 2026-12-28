# ssd1306-oled — STM32F407 I2C OLED

## 目的

Drive an SSD1306 128x64 OLED over I2C1 with a complete project
template.

## 原理

PA6/PA7 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets
I2C1 to 400 kHz, 7-bit addressing. The SSD1306 at 7-bit address
0x3C is initialized with display off, addressing mode, multiplex
ratio 0x3F, segment remap, scan direction, charge pump, and
display on. `oled_clear` writes 1024 zero bytes; `oled_draw_pixel`
sets one pixel via page/column addressing. Independent rewrite;
reference Rajssss/ssd1306_stm32_driver (MIT, WIP, no .ioc).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | SSD1306 module, 7-bit address 0x3C |
| I2C1 SDA | PA7 | SSD1306 module, 7-bit address 0x3C |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ssd1306 ready`, then the display clears
and shows two corner pixels. If no device answers it prints
`no device`.

## 构建

```sh
cmake -S examples/stm32f4/ssd1306-oled -B build/ssd1306-oled \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ssd1306-oled
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with an SSD1306
module wired to PA6/PA7.

## 状态

Build VERIFIED (Round 13). Hardware INCONCLUSIVE — F446 board and
SSD1306 availability were not confirmed and flashing/rendering were not run.
