# mpu9250 — STM32F407 I2C + Madgwick2

## 目的

Read the MPU9250 9-axis IMU over I2C, fuse gyro and accelerometer
with a Madgwick2 attitude filter, and print pitch/roll/yaw.

## 原理

PA6/PA7 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets I2C1
to 100 kHz, 7-bit addressing. `HAL_I2C_Mem_Read`/`HAL_I2C_Mem_Write`
access the MPU9250 at 7-bit address 0x68: WHO_AM_I (0x75) must read
0x71, then PWR_MGMT_1 (0x6B) = 0, ACCEL_CONFIG (0x1B) = 0,
GYRO_CONFIG (0x1A) = 0, EXT_INT_CONFIG (0x37) = 0x02. The 14-byte
data block at 0x3B is read as big-endian int16 values; accel scaled
by 16384, gyro by 131. A Madgwick2 quaternion update (beta 0.02,
10 ms step) fuses gyro and accel; Euler angles print over USART2
(PA2/PA3, 115200 8N1). Trigonometric helpers are software
approximations because the soft-float libm lacks float variants.
Independent rewrite; reference SpiralCrab/MPU9250_STM32F411CE (MIT),
which itself builds on Kris Winer's MPU9250 work.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | MPU9250 module, 7-bit address 0x68 |
| I2C1 SDA | PA7 | MPU9250 module, 7-bit address 0x68 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `mpu9250 start`, `who=0x71`, then
`pitch=`, `roll=`, and `yaw=` values every 100 ms. If the sensor is
absent it prints `no device`.

## 构建

```sh
cmake -S examples/stm32f4/mpu9250 -B build/mpu9250 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/mpu9250
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with an MPU9250
module wired to PA6/PA7 and check plausible attitude values.

## 状态

Build VERIFIED (Round 11). Hardware INCONCLUSIVE — MPU9250 availability
was not confirmed and flashing/reading were not run.
