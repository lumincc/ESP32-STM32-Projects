# bh1750 — STM32F407 BH1750 light sensor

## 目的

Read ambient light intensity from a BH1750 sensor over I2C1 and
print lux values over UART.

## 原理

PA6/PA7 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets
I2C1 to 100 kHz, 7-bit addressing. The BH1750 at 7-bit address
0x23 is powered on (0x07), then continuous high-resolution mode
(0x10) is issued; after 180 ms a 2-byte big-endian raw value is
read and converted with lux_x100 = raw * 1200 / 10. Results print
over USART2 (PA2/PA3, 115200 8N1). Independent rewrite;
reference the local STM32 tutorial archive Hardware/BH1750
direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | BH1750 module, 7-bit address 0x23 |
| I2C1 SDA | PA7 | BH1750 module, 7-bit address 0x23 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `bh1750 ready`, then every second
prints `lux_x100=NNNNN`. If the sensor is absent it prints
`no device`.

## 构建

```sh
cmake -S examples/stm32f4/bh1750 -B build/bh1750 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/bh1750
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with a BH1750
module wired to PA6/PA7 and check plausible lux values.

## 状态

Build VERIFIED (Round 16). Hardware INCONCLUSIVE — BH1750
availability was not confirmed and flashing/reading were not run.
