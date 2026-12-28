# i2c — STM32F407 I2C1 scan

## 目的

Scan 7-bit I2C addresses 0x20-0x7F and print every responding device
over UART.

## 原理

PA6/PA7 are `GPIO_AF4_I2C1` pull-up alternate-function pins.
`HAL_I2C_Init()` sets I2C1 to 100 kHz, 7-bit addressing. The loop
calls `HAL_I2C_IsDeviceReady()` for each address from 0x20 to 0x7F and
prints `found 0xXX`; if none respond it prints `none`. Results go over
USART2 (PA2/PA3, 115200 8N1).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | No external device needed; attach an I2C device to SCL/SDA |
| I2C1 SDA | PA7 | No external device needed; attach an I2C device to SCL/SDA |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `scan 0x20-0x7F`, then `found 0xXX` for
each responding device, or `none` if none respond, then `done`.

## 构建

```sh
cmake -S examples/stm32f4/i2c -B build/i2c \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/i2c
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify by connecting an
I2C device and checking its address appears in the scan.

## 状态

Build VERIFIED (Round 3). Hardware scan INCONCLUSIVE — no device was
attached and flashing was not run.
