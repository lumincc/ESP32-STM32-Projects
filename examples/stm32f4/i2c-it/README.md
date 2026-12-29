# i2c-it — STM32F407 I2C transfer with interrupt

## 目的

Scan I2C addresses 0x20–0x7F with interrupt-driven
`HAL_I2C_Master_Transmit_IT` and report found devices over
UART, using no external hardware.

## 原理

I2C1 (PA6 SCL, PA7 SDA, `GPIO_AF4_I2C1`) runs at 100 kHz,
7-bit addressing. Each address gets an interrupt transmit of
one byte; `I2C1_EV_IRQHandler` and `I2C1_ER_IRQHandler`
route to `HAL_I2C_EV_IRQHandler`/`HAL_I2C_ER_IRQHandler`,
and `HAL_I2C_MasterTxCpltCallback` sets a completion flag
the scan waits on. A blocking `HAL_I2C_IsDeviceReady`
confirms the device before reporting it. Results print over
USART2 (PA2/PA3, 115200 8N1). Independent rewrite; reference
the local STM32 tutorial archive Hardware direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | No external device needed |
| I2C1 SDA | PA7 | No external device needed |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `i2c-it ready`, then `found 0xXX`
for each responding address, or `none`, then `done`.

## 构建

```sh
cmake -S examples/stm32f4/i2c-it -B build/i2c-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/i2c-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify the
scan output on USART2.

## 状态

Build VERIFIED (Round 29). Hardware INCONCLUSIVE — on-board I2C
behavior was not flashed or observed.
