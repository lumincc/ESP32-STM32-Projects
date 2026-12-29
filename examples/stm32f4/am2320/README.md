# am2320 — STM32F407 AM2320 temperature/humidity sensor

## 目的

Initialize an AM2320 over I2C1 (PB8/PB9) and read temperature
and humidity, printing them over UART.

## 原理

PB8/PB9 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets
I2C1 to 100 kHz, 7-bit addressing. `am2320_Init()` checks the
device at 7-bit address 0x23. `am2320_GetTemperatureAndHumidity()`
sends command `03 00 00 04`, waits 500 ms, and reads 4 bytes:
humidity big-endian (`rh_x10`) and temperature big-endian
(`temp_x10`, signed). Results print over USART2 (PA2/PA3,
115200 8N1). Independent rewrite; upstream reference is
SimpleMethod/STM32-AM2320 (MIT, library files only) — this
implementation is rewritten for HAL and adds the full CubeMX
project structure.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PB8 | AM2320 module, 7-bit address 0x23 |
| I2C1 SDA | PB9 | AM2320 module, 7-bit address 0x23 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `am2320 ready`, then every 2 seconds
prints `rh_x10=NNNNN` and `temp_x10=NNNNN`. If the sensor is
absent it prints `no device` and halts. Read failures print
`read fail` and retry.

## 构建

```sh
cmake -S examples/stm32f4/am2320 -B build/am2320 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/am2320
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
AM2320 module wired to PB8/PB9 and check plausible temperature
and humidity values.

## 状态

Build VERIFIED (Round 30). Hardware INCONCLUSIVE — AM2320 module
availability was not confirmed and flashing/reading were not run.
