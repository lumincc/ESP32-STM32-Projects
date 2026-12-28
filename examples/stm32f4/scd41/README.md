# scd41 — STM32F407 I2C1 CO2 sensor

## 目的

Read CO2, humidity, and temperature from an SCD41 sensor over I2C1 and
print them over UART.

## 原理

PB8/PB9 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets I2C1
to 100 kHz, 7-bit addressing. The driver sends 2-byte big-endian
commands with `HAL_I2C_Master_Transmit` and reads replies with
`HAL_I2C_Master_Receive`: start measurement (0x0010), then every 5 s
request a measurement (0x1003) and read 6 bytes — CO2 ppm, humidity
x10, and signed temperature x10 (all big-endian). Results print over
USART2 (PA2/PA3, 115200 8N1). Independent rewrite; reference
EvgC/f446-scd41 (MIT, NUCLEO-F446RE, F4 family).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PB8 | SCD41 module, 7-bit address 0x62 |
| I2C1 SDA | PB9 | SCD41 module, 7-bit address 0x62 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `scd41 start` and `measuring`, then every
5 s prints `co2=NNNNN`, `rh_x10=NNNNN`, and `t_x10=NNNNN`. If the
sensor is absent it prints `no device`.

## 构建

```sh
cmake -S examples/stm32f4/scd41 -B build/scd41 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/scd41
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with an SCD41
module wired to PB8/PB9 and check plausible CO2/humidity/temperature.

## 状态

Build VERIFIED (Round 8). Hardware INCONCLUSIVE — SCD41 availability
was not confirmed and flashing/reading were not run.
