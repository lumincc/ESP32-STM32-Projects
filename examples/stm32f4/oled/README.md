# oled — STM32F407 OLED display

## 目的

Initialize an SSD1306-class OLED over I2C1, clear the screen,
and draw a full border frame, reporting readiness over UART.

## 原理

PA6/PA7 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets
I2C1 to 400 kHz, 7-bit addressing. The display at 7-bit address
0x3C is initialized with a command sequence (display off,
page addressing, 64 rows, charge pump, display on), then cleared
with 1024 zero bytes and a border drawn pixel by pixel via page
and column commands. Status prints over USART2 (PA2/PA3, 115200
8N1). Independent rewrite; reference the local STM32 tutorial
archive lesson 02 (OLED+IIC) and Hardware/OLED direction
(F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | OLED module, 7-bit address 0x3C |
| I2C1 SDA | PA7 | OLED module, 7-bit address 0x3C |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `oled ready`, then the display shows
a rectangular border. If the display is absent it prints
`no device` and halts.

## 构建

```sh
cmake -S examples/stm32f4/oled -B build/oled \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/oled
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
OLED module wired to PA6/PA7 and check the border frame.

## 状态

Build VERIFIED (Round 23). Hardware INCONCLUSIVE — OLED module
availability was not confirmed and flashing/rendering were not run.
