# m24c64 — STM32F407 M24C64 I2C EEPROM

## 目的

Exercise an M24C64 EEPROM over I2C1: erase all 256 pages with
0xFF, then write and verify a 40-byte pattern spanning a page
boundary.

## 原理

PA6/PA7 are `GPIO_AF4_I2C1` pull-up pins. `HAL_I2C_Init()` sets
I2C1 to 100 kHz, 7-bit addressing. The chip at 7-bit address
0x50 (bus address 0xA0) uses a 16-bit memory address. Writes
split automatically into 32-byte page chunks via
`HAL_I2C_Mem_Write` with a 5 ms delay between pages; reads use
`HAL_I2C_Mem_Read`. Results print over USART2 (PA2/PA3, 115200
8N1). Independent rewrite; upstream reference is
patsao_glou/st-m24c64 (MIT, driver files only) — this
implementation is rewritten for HAL and adds the full CubeMX
project structure.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | M24C64 module, bus address 0xA0 |
| I2C1 SDA | PA7 | M24C64 module, bus address 0xA0 |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `m24c64 ready`, then `erased`,
`verify ok`, `byte28=0x00`, and `byte67=0x27`. If the chip is
absent it prints `no device` and halts. Write failures print
`write fail` or `erase fail page=NNNNNN`.

## 构建

```sh
cmake -S examples/stm32f4/m24c64 -B build/m24c64 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/m24c64
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
M24C64 module wired to PA6/PA7 and check `verify ok` on UART.

## 状态

Build VERIFIED (Round 24). Hardware INCONCLUSIVE — M24C64 module
availability was not confirmed and flashing/read/write were not run.

## 深度文档（Round 43）

### 原理与数据流

The M24C64 is accessed over I2C1 (PA6/PA7, 100 kHz,
7-bit address 0x50 passed as `M24C64_ADDR7 << 1`) with
`HAL_I2C_Mem_Write`/`HAL_I2C_Mem_Read` and a 16-bit
memory address. `eeprom_write_page()` splits writes at
32-byte page boundaries (the M24C64 page size), issuing
one `HAL_I2C_Mem_Write` per chunk with a 5 ms delay
between chunks for the internal write cycle. At startup
the firmware checks `HAL_I2C_IsDeviceReady` and halts
forever on failure, then erases the whole chip by writing
0xFF pages across all 256 pages (8192 bytes), then writes
40 bytes of `0..39` at address 28 (spanning the page
boundary at 32), reads them back, and prints `verify ok`
or `verify mismatch` plus the first and last bytes. The
erase takes about 256 x 5 ms plus transfer time.

### 引脚与器件表

| Signal | Pin | Alternate function | Notes |
| --- | --- | --- | --- |
| I2C1 SCL | PA6 | `GPIO_AF4_I2C1` | pull-up, 100 kHz |
| I2C1 SDA | PA7 | `GPIO_AF4_I2C1` | pull-up, 7-bit address 0x50 |
| USART2 TX | PA2 | `GPIO_AF7_USART2` | 115200 8N1 |
| USART2 RX | PA3 | `GPIO_AF7_USART2` | 115200 8N1 |
| Device | M24C64 | I2C EEPROM | 8192 bytes, 32-byte pages |

### 关键参数与调优

- Page size 32 bytes: `eeprom_write_page` computes
  `chunk = 32 - (addr % 32)` and caps it at the remaining
  length, so a write never crosses a page boundary.
- The 5 ms delay between chunks covers the M24C64's
  internal write cycle (up to 5 ms); shortening it risks
  writing into a busy device.
- 16-bit memory addressing (`I2C_MEMADD_SIZE_16BIT`) is
  required for the full 8192-byte space; 8-bit addressing
  would wrap at 256 bytes.
- The full-chip erase writes 0xFF pages — it does not
  use any block-erase command (the M24C64 has none).
- `HAL_I2C_IsDeviceReady` failure halts the loop forever;
  the chip is assumed present at boot.

### 预期输出与故障排查

- Expected: `m24c64 ready`, `erased`, `verify ok`,
  `byte28=0x00`, `byte67=0x27` (39).
- `no device` and silence: SDA/SCL swapped, pull-ups
  missing, or wrong address (0x50 is A2/A1/A0 low).
- `erase fail page=NNNNN`: a page write timed out —
  usually a bus fault or a too-short write-cycle delay.
- `verify mismatch`: the read-back differs — a page
  boundary bug or a write cycle interrupted mid-chunk.
- `write fail` / `read fail`: transfer timeout; retry
  after checking the wiring.
- No `m24c64 ready`: board not flashed or USART2 not
  attached.
