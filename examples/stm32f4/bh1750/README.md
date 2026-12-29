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

## 深度文档（Round 40）

### 原理与数据流

The BH1750 is accessed over I2C1 (PA6/PA7, 100 kHz,
7-bit address 0x23 passed as `0x23U << 1`) with
`HAL_I2C_Master_Transmit`/`HAL_I2C_Master_Receive` and a
100 ms timeout. At startup the firmware checks
`HAL_I2C_IsDeviceReady` (2 trials), prints `no device`
and halts forever on failure, then writes power-on (0x07).
The loop writes continuous high-resolution mode (0x10),
waits 180 ms for the measurement, reads 2 bytes
(big-endian), and converts with `lux_x100 = raw * 1200 /
10` (1.2 lux per count, scaled by 100). Each failure path
prints `power fail`, `cont fail`, or `read fail` and
continues. The 180 ms delay is the datasheet's maximum
measurement time for high-resolution mode (120 ms typical,
180 ms max) plus margin. No register pointer is used —
the BH1750 has none; commands are single bytes.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| I2C1 SCL | PA6 | `GPIO_AF4_I2C1` | pull-up, 100 kHz |
| I2C1 SDA | PA7 | `GPIO_AF4_I2C1` | pull-up, 7-bit address 0x23 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | BH1750 | I2C | power-on 0x07, continuous H-res 0x10 |

### 关键参数与调优

- Mode 0x10 (continuous high resolution): 1 lux resolution,
  120-180 ms measurement time. The 180 ms wait matches the
  maximum; reducing it risks reading stale data.
- Conversion `raw * 1200 / 10`: 1.2 lux per count scaled
  by 100. The raw value saturates at 0xFFFF (about 65,535
  lux equivalent).
- `HAL_I2C_IsDeviceReady` failure halts the loop forever
  (`for (;;) HAL_Delay(100)`) — the sensor is assumed
  present at boot; re-check wiring instead of rebooting
  the firmware.
- Address 0x23 (ADDR pin low); modules with ADDR high use
  0x5C — change `BH1750_ADDR` if the module differs.
- Poll interval is 1 s plus the 180 ms measurement wait.

### 预期输出与故障排查

- Expected: `bh1750 ready`, then `lux_x100=NNNNN` every
  about 1.2 s.
- `no device` and silence: SDA/SCL swapped, pull-ups
  missing, or wrong address (0x23 vs 0x5C).
- `power fail` once at startup: the 0x07 write timed out;
  the loop still runs because the mode write follows.
- `cont fail` / `read fail` repeatedly: bus fault or
  module absent after boot; the loop retries every 200 ms.
- `lux_x100` frozen at 0: reading before the measurement
  completes — the 180 ms wait is load-bearing.
- Readings saturate: raw at 0xFFFF means over-range light,
  not a firmware fault.
