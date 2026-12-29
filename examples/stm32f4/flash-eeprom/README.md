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

## 深度文档（Round 47）

### 原理

`flash-eeprom` 用 STM32F407 片内 Flash 的 Sector 11（128 KiB）
做追加写日志：链接脚本把固件限制在 1 MiB 内，Sector 11 的
前 256 个 word 作为存储区。`eeprom_init` 检查 word 0 是否为
魔数 `0x45504552`（"EEPR"），不匹配时整扇区擦除并写魔数。
`eeprom_store` 用 `eeprom_find_next` 扫描第一个 `0xFFFFFFFF`
（已擦除）空位，依次写入 `seq + 1` 与 `value` 两个 word；
`eeprom_last_value` 从 word 1 顺序扫描 `(seq, value)` 对，
遇到 `0xFFFFFFFF` 停止，返回最后一个有效记录。满 256 个
word 时 `eeprom_find_next` 返回 0，`eeprom_store` 擦除扇区
并重写魔数，日志从头开始（旧数据丢失）。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 存储区 | Sector 11（0x080E0000） | 前 256 个 word，1 KiB |

Flash 参数：`FLASH_TYPEPROGRAM_WORD`、`FLASH_SECTOR_11`、
`FLASH_BANK_1`、`FLASH_VOLTAGE_RANGE_3`。每次编程/擦除前
`HAL_FLASH_Unlock()`，完成后 `HAL_FLASH_Lock()`。

### 关键参数与调优

- 追加写而非覆盖：Flash 只能从 1 写 0，编程过的 word 不能
  直接改，必须整扇区擦除；`eeprom_find_next` 找 `0xFFFFFFFF`
  空位正是利用擦除态全 1 的特性。
- 扇区擦除粒度 128 KiB：一次擦除会清掉整个 Sector 11，
  所以存储区必须与固件代码隔离——链接脚本的 FLASH
  大小为 1 MiB，固件占用远小于此，Sector 11 保持空闲。
- `eeprom_last_value` 的扫描步进是 `i++` 再 `i++`（每条记录
  占 2 个 word）；若记录格式改成单 word，扫描逻辑要同步改。
- 擦除/编程无超时检查：`HAL_FLASHEx_Erase` 与
  `HAL_FLASH_Program` 的返回值未校验，擦除失败时
  `eeprom_store` 仍会尝试写入并可能写坏日志；生产实现
  应检查返回值并在失败时重试或上报。
- 寿命：F4 Flash 擦写寿命约 10k 次，满 256 条记录擦一次
  扇区，约 2.5M 次写入才耗尽；频繁写入场景应评估寿命。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` / `last_value=`
（上电前保存的值），写入 12345 后 `after_store_seq=` /
`after_store_value=12345`，最后 `flash-eeprom done`；复位后
`last_value` 应仍为 12345。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 复位后 `last_value` 丢失 | Sector 11 被擦除或魔数不匹配 | 检查 `eeprom_init` 与固件占用 |
| 写入后读回错误 | 编程未完成就读取 | 检查 `HAL_FLASH_Program` 返回值 |
| 日志突然清空 | 存储区写满触发擦除 | 满 256 条时擦除重写，属预期行为 |
| 擦除失败 | 电压范围/解锁问题 | 核对 `FLASH_VOLTAGE_RANGE_3` 与 Unlock |
| `last_seq` 不递增 | 扫描步进错误 | 确认每条记录占 2 个 word |

硬件行为 INCONCLUSIVE：未烧录、未验证擦除/编程持久性。
