# ina219 — STM32F407 INA219 current/voltage monitor

## 目的

Read shunt voltage, bus voltage, and power from an INA219 over I2C1
and print the readings over UART.

## 原理

PA6/PA7 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets
I2C1 to 100 kHz, 7-bit addressing. The INA219 at 7-bit address
0x48 is configured (register 0x00 = 0x3997), then shunt (0x01),
bus (0x02), and power (0x03) registers are read with
`HAL_I2C_Mem_Read()` and printed over USART2 (PA2/PA3, 115200 8N1).
Shunt values are signed; bus values are shifted by 1 LSB (2 mV).
Independent rewrite; reference the local STM32 tutorial archive
Hardware direction (F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | INA219 module, 7-bit address 0x48 |
| I2C1 SDA | PA7 | INA219 module, 7-bit address 0x48 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ina219 ready`, then every 500 ms prints
`shunt_mv=NNNNN`, `bus_mv=NNNNN`, and `power=NNNNN`. If the sensor
is absent it prints `no device` and halts. Read failures print
`read fail` and retry.

## 构建

```sh
cmake -S examples/stm32f4/ina219 -B build/ina219 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ina219
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
INA219 module wired to PA6/PA7 and check plausible shunt/bus/power
values under a known load.

## 状态

Build VERIFIED (Round 17). Hardware INCONCLUSIVE — INA219 module
availability was not confirmed and flashing/reading were not run.

## 深度文档（Round 40）

### 原理与数据流

The INA219 is accessed over I2C1 (PA6/PA7, 100 kHz,
7-bit address 0x48 passed as `0x48U << 1`) with
`HAL_I2C_Mem_Write`/`HAL_I2C_Mem_Read` (8-bit register
address, 2-byte big-endian values) and a 100 ms timeout.
At startup the firmware checks `HAL_I2C_IsDeviceReady`
and halts forever on failure, then resets the device by
writing 0x0000 to the config register (0x00) and zeroes
calibration (0x05), shunt (0x01), bus (0x02), power (0x03)
and current (0x04) registers before writing config 0x3997.
The loop reads shunt (0x01), bus (0x02) and power (0x03),
decoding the shunt value as sign-magnitude (bit 15 set
means negative) and printing `shunt_mv=`, `bus_mv=`
(bus value >> 1, i.e. 4 mV LSB), and raw `power=`. No
calibration value is programmed, so shunt millivolts are
the only physically meaningful output; current and power
units depend on the calibration constant, which is 0 here.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| I2C1 SCL | PA6 | `GPIO_AF4_I2C1` | pull-up, 100 kHz |
| I2C1 SDA | PA7 | `GPIO_AF4_I2C1` | pull-up, 7-bit address 0x48 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | INA219 | I2C | config 0x00, shunt 0x01, bus 0x02, power 0x03, calibration 0x05 |

### 关键参数与调优

- Config 0x3997: shunt and bus conversion times set to
  532 µs, averaging disabled, continuous shunt+bus mode.
  The reset write of 0x0000 to config before 0x3997 is
  required to clear any previous state.
- Calibration is written as 0x0000, so the current and
  power registers have no defined scale — only `shunt_mv`
  and `bus_mv` are trustworthy. Set calibration
  (0x05 = 0x0800 for a 0.1 ohm shunt at 40 mA) for real
  current/power readings.
- Bus voltage uses `bus_mv >> 1` (4 mV per LSB); the
  conversion flag (bit 0) is ignored.
- Shunt sign decoding treats bit 15 as sign and the low
  15 bits as magnitude; `print_signed` prints `-` for
  negative values.
- Poll interval is 500 ms plus three register reads.

### 预期输出与故障排查

- Expected: `ina219 ready`, then `shunt_mv=`, `bus_mv=`,
  `power=` every 500 ms.
- `no device` and silence: SDA/SCL swapped, pull-ups
  missing, or wrong address (0x48 is the A0/A1-low
  address; other strap combinations use 0x40-0x4F).
- `read fail` repeatedly: bus fault or module absent
  after boot; the loop retries every 200 ms.
- `shunt_mv` stuck at 0: no load current through the
  shunt, or the shunt is not in series with the load.
- `power=` always 0: expected — calibration is 0, so the
  power register has no scale. Program 0x05 for real
  power values.
- `bus_mv` half the expected voltage: the >> 1 shift
  already accounts for the 4 mV LSB; check the sense
  resistor tap instead.
