# bno055 — STM32F407 Bosch BNO055 9-axis IMU

## 目的

Read accelerometer, gyroscope, temperature, Euler angles, and
quaternion data from a BNO055 over I2C1 and print them over UART.

## 原理

PA6/PA7 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets
I2C1 to 100 kHz, 7-bit addressing. The chip at 7-bit address
0x29 (handle `hi2c1`) is checked via chip ID register 0x0A
(0x0A), then accelerometer (0x08), gyroscope (0x0E),
temperature (0x15), Euler (0x1A), and quaternion (0x20) blocks
are read with `HAL_I2C_Mem_Read` and printed as signed
little-endian values over USART2 (PA2/PA3, 115200 8N1).
Units are raw register values; conversion factors are
configurable by the caller. Independent rewrite; upstream
reference is d-mironov/Bosch-BNO055-STM32 (MIT) — this
implementation is not production-grade, uses no interrupt or
DMA, and needs measured verification.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | BNO055 module, 7-bit address 0x29 |
| I2C1 SDA | PA7 | BNO055 module, 7-bit address 0x29 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `bno055 ready`, then every 500 ms
prints `acc_x`, `acc_y`, `acc_z`, `gyro_x`, `gyro_y`, `gyro_z`,
`temp_c`, `heading`, `roll`, `pitch`, and `quat_w/x/y/z`.
Absent or bad chip ID prints `no device` or `bad chip id`.

## 构建

```sh
cmake -S examples/stm32f4/bno055 -B build/bno055 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/bno055
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
BNO055 module wired to PA6/PA7 and compare Euler/quaternion
values against a known orientation.

## 状态

Build VERIFIED (Round 28). Hardware INCONCLUSIVE — BNO055 module
availability was not confirmed and flashing/reading were not run.
