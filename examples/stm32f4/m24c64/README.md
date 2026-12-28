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
