# bmp388 — STM32F407 I2C3

## 目的

Probe a BMP388 pressure sensor over I2C3 and print its chip ID and raw
pressure/temperature data over UART.

## 原理

PA8/PB4 are `GPIO_AF4_I2C3` pull-up pins. `HAL_I2C_Init()` sets I2C3
to 100 kHz, 7-bit addressing. `HAL_I2C_Mem_Read`/`HAL_I2C_Mem_Write`
access the BMP388 at 7-bit address 0x76: read chip ID at register
0x00, write operating mode 0x13 to register 0x1C, then read 6 raw
bytes at register 0x04. Results print over USART2 (PA2/PA3, 115200
8N1). Independent rewrite; reference kasmozcn/bmp388_stm32f401 (MIT).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C3 SCL | PA8 | BMP388 module, 7-bit address 0x76 |
| I2C3 SDA | PB4 | BMP388 module, 7-bit address 0x76 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `bmp388 start`, then `chip_id=0x` plus the
read value (expected 0x10 for BMP388) and `raw ok` or `raw fail`.
If no device responds it prints `no device`.

## 构建

```sh
cmake -S examples/stm32f4/bmp388 -B build/bmp388 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/bmp388
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from this
lane. Use `openocd` once a board is attached. Verify with a BMP388
module wired to PA8/PB4 and check `chip_id=0x10`.

## 状态

Build VERIFIED (Round 6). Hardware INCONCLUSIVE — BMP388 availability
was not confirmed and flashing/reading were not run.

## 深度文档

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| I2C3 SCL | PA8 | `GPIO_AF4_I2C3` | pull-up |
| I2C3 SDA | PB4 | `GPIO_AF4_I2C3` | pull-up |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |

### 关键参数与调优

- I2C3: 100 kHz, 7-bit addressing, duty cycle 2.
- BMP388: 7-bit address 0x76; chip ID register 0x00 (expected 0x10); operating mode 0x13 written to 0x1C; raw data 6 bytes at 0x04.
- Timeout: 100 ms per `HAL_I2C_Mem_*` call.

### 故障排查

- `no device`: I2C3 pins not wired, module absent, or address mismatch.
- `chip_id` not 0x10: wrong module or bus fault.
- `raw fail`: register write rejected; check 0x1C write status.

## 深度文档（Round 33）

### 原理与数据流

The firmware is a single-shot probe, not a continuous logger. It
initializes I2C3, then performs three transactions in order:
(1) read register 0x00 (chip ID, expected 0x10) to prove the
device exists on the bus; (2) write operating mode 0x13 to
register 0x1C to select the forced/ultra-low-power measurement
mode; (3) read 6 raw bytes at register 0x04 (pressure x3,
temperature x3, little-endian signed 24-bit). Each transaction
uses `HAL_I2C_Mem_Read`/`HAL_I2C_Mem_Write` with a 100 ms
timeout and a status check before printing. No calibration
coefficients (registers 0x30-0x3F) are read, so raw values are
not converted to pascals or degrees Celsius — the instance
verifies bus access and register response only.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| I2C3 SCL | PA8 | `GPIO_AF4_I2C3` | pull-up, 100 kHz |
| I2C3 SDA | PB4 | `GPIO_AF4_I2C3` | pull-up, 7-bit address 0x76 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | BMP388 | I2C | chip ID register 0x00, mode register 0x1C, data register 0x04 |

### 关键参数与调优

- Bus: 100 kHz (safe for a 3.3 V pull-up module; raise only
  with verified pull-up strength and module timing).
- Address: 7-bit 0x76 (bus address 0xEC); if the module variant
  uses a different ADDR pin state, re-verify the address first.
- Mode byte 0x13: select before the data read; a stale mode
  means the 6-byte read returns previous conversion data.
- Timeout 100 ms per transaction: shorten only on a fast,
  verified bus; keep it for marginal wiring.
- To get physical units, add calibration reads (0x30-0x3F) and
  the datasheet compensation formulas — out of scope for this
  probe build.

### 预期输出与故障排查

- Expected: `bmp388 start`, `chip_id=0x10`, `raw ok` (6 bytes
  printed as raw values).
- `no device` at the chip-ID read: SDA/SCL swapped, pull-ups
  missing, module absent, or wrong address — check wiring first.
- `chip_id` not 0x10 but a read succeeded: wrong sensor type on
  the bus (e.g. another I2C part answering at 0x76).
- `raw fail` after a good chip ID: mode write rejected — retry
  the 0x1C write and confirm its status before reading 0x04.
- Raw bytes all zero or repeated: mode not selected or sensor
  not converting; wait between write and read.

## 深度文档（Round 36）

### 原理与数据流

The probe is a single pass with no loop. `bmp388_read()` and
`bmp388_write()` wrap `HAL_I2C_Mem_Read`/`HAL_I2C_Mem_Write`
against 7-bit address 0x76 (passed as `0x76U << 1`) with
`I2C_MEMADD_SIZE_8BIT` and a 100 ms timeout. The main flow
reads chip ID 0x00 first and branches on `HAL_OK`: on failure
it prints `no device` and stops; on success it prints the
hex chip ID, writes mode 0x13 to register 0x1C, then reads
6 bytes from register 0x04 and prints `raw ok` or `raw fail`.
The 6 raw bytes are never printed individually and never
converted — the instance proves bus access and register
response only. `GeneralCallMode` and `NoStretchMode` are
disabled, and `OwnAddress1`/`OwnAddress2` are 0 because the
board acts as master only. The I2C3 pins use `GPIO_PULLUP`
in the GPIO config; the module's own pull-ups still matter
for bus rise time at 100 kHz.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| I2C3 SCL | PA8 | `GPIO_AF4_I2C3` | pull-up, 100 kHz, duty cycle 2 |
| I2C3 SDA | PB4 | `GPIO_AF4_I2C3` | pull-up, 7-bit address 0x76 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | BMP388 | I2C | chip ID 0x00 (0x10), mode 0x1C, data 0x04 |

### 关键参数与调优

- Bus address shift: `0x76U << 1` — the HAL expects the
  8-bit bus address; forgetting the shift reads address
  0x3B and the probe reports `no device`.
- Timeout 100 ms per transaction; `HAL_I2C_Mem_*` returns
  `HAL_ERROR`/`HAL_TIMEOUT` on NACK — the code branches on
  `!= HAL_OK`, so any failure path is covered.
- Mode 0x13 written before the data read; the read does not
  wait for conversion, so `raw ok` only proves the register
  answered, not that fresh data is present.
- Duty cycle 2 (`I2C_DUTYCYCLE_2`) is the standard 2:1
  low:high split; change only with verified bus timing.
- Physical units need calibration coefficients (0x30-0x3F)
  and the datasheet compensation formulas — out of scope.

### 预期输出与故障排查

- Expected: `bmp388 start`, `chip_id=0x10`, `raw ok`.
- `no device` only: the chip-ID read failed — SDA/SCL
  swapped, pull-ups missing, module absent, or address
  shift error; check wiring before code changes.
- `chip_id` hex printed but not 0x10: a different I2C part
  answers at 0x76, or the wrong sensor is wired.
- `raw fail` after a good chip ID: the 0x1C write or the
  0x04 read timed out — re-run and watch whether the failure
  is stable or intermittent (wiring vs. conversion timing).
- `raw ok` with no byte dump: expected behavior — bytes are
  captured into `data[6]` and discarded; add a hex print to
  inspect them.
