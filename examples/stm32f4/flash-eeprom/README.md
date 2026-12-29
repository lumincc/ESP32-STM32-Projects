# flash-eeprom — STM32F407 internal flash EEPROM emulation

## 目的

Emulate a byte-addressable EEPROM store in the STM32F407's
internal flash (sector 11), with an append-only word log,
magic header, and wear-aware reset. No external hardware is
needed.

## 原理

Flash cannot be overwritten in place, so the store is an
append-only log of (sequence, value) word pairs in the first
256 words of sector 11 (`0x080E0000`). `eeprom_init()`
checks word 0 for the magic `0x45504552` ("EEPR"); on a
mismatch it erases the sector with `HAL_FLASHEx_Erase`
(`FLASH_TYPEERASE_SECTORS`, `FLASH_SECTOR_11`, voltage
range 3) and programs the magic. `eeprom_find_next()` scans
from word 1 for the first erased slot (`0xFFFFFFFF`);
`eeprom_store()` programs (sequence+1, value) there, or
erases and restarts the log when the store is full.
`eeprom_last_value()` scans the log and returns the last
record. All programming goes through `HAL_FLASH_Unlock` /
`HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD)` /
`HAL_FLASH_Lock`. At startup the firmware prints the last
stored sequence/value, stores `12345`, and prints the new
last record. Independent rewrite; no reference
implementation was copied.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |
| Store | Sector 11, 0x080E0000 | Internal flash, 256 words |

## 预期行为

After flashing, UART prints `flash-eeprom ready`, then
`last_seq=` and `last_value=` (from previous runs, or
zeros on first boot), then `after_store_seq=` and
`after_store_value=` (12345), then `flash-eeprom done`.

## 构建

```sh
cmake -S examples/stm32f4/flash-eeprom -B build/flash-eeprom \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/flash-eeprom
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
resetting the board twice: `last_value=` should read 12345
on the second boot, proving persistence across reset.

## 状态

Build VERIFIED (Round 39). Hardware INCONCLUSIVE — flash
erase/program behavior was not flashed or observed.
