# uc1609 — STM32F407 SPI1 + DMA + timer refresh

## 目的

Drive a UC1609 192x64 dot-matrix LCD over SPI1 at 42 Mbps, refreshing
the framebuffer from a timer interrupt through DMA.

## 原理

PA7/PA5 are `GPIO_AF5_SPI1` pins; PA4 is a software CS (pull-down idle)
and PA3 is the command/data selector. `HAL_SPI_Init()` sets SPI1 to
prescaler 2 (84 MHz APB2 / 2 = 42 Mbps), CPOL low, CPHA 1-edge,
software NSS. A 384-byte framebuffer (24 columns x 8 pages x 2 bytes)
is written with `HAL_SPI_Transmit_DMA` using DMA2 Stream3 (channel 3,
memory-to-peripheral); `HAL_SPI_TxCpltCallback` tracks completion.
TIM2 (1 Hz) raises `refresh_pending`, and the main loop refreshes the
framebuffer. Commands use prefix 0xC0 and data prefix 0x40. Init:
display off, bias, DC-DC on, contrast, display on. Independent
rewrite; reference bg4uvr/stm32f401ccu_uc1609lcd_drv (MIT). The
reference README states its character/drawing sources came from the
internet and cannot be traced; this implementation draws its own
test pattern and does not reuse those sources.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SPI1 MOSI | PA7 | UC1609 module |
| SPI1 SCK | PA5 | UC1609 module |
| CS | PA4 | UC1609 module |
| DC | PA3 | UC1609 module |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `uc1609 ready` and the display shows a
test pattern refreshed every second. The framebuffer pattern cycles
through pixel values.

## 构建

```sh
cmake -S examples/stm32f4/uc1609 -B build/uc1609 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/uc1609
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify the test pattern
on the UC1609 module wired to PA3/PA4/PA5/PA7.

## 状态

Build VERIFIED (Round 10). Hardware INCONCLUSIVE — UC1609 module
availability was not confirmed and flashing/rendering were not run.
