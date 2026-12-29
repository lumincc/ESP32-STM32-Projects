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

## 深度文档（Round 48）

### 原理

本页复盘 Flash 物理约束对日志设计的决定：Flash 擦除以扇区
为单位（F4 的 Sector 11 为 128 KiB），编程以 word 为单位，
且只能把位从 1 翻转为 0——已编程的 word 无法直接修改，
必须整扇区擦除后重写。`eeprom_store` 因此采用追加写：
`eeprom_find_next` 找第一个 `0xFFFFFFFF`（擦除态全 1）空位，
写 `(seq + 1, value)` 两个 word；`eeprom_last_value` 从
word 1 顺序扫描，遇到 `0xFFFFFFFF` 即停止并返回最后一条。
`seq` 单调递增使“最后一条”定义明确：即使擦除/编程中断电，
未写完的记录只会留下一个 `0xFFFFFFFF` 终止符或半条记录，
扫描在终止符处停下，不会读到垃圾数据（半条记录的 `seq`
已写而 `value` 未写时，`flash_word(i + 1)` 读到 `0xFFFFFFFF`，
该值会被当作 `last_value` 返回——写入顺序 seq 先、value
后保证了这种情况最多影响最后一条）。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 存储区 | Sector 11（0x080E0000） | 前 256 个 word，1 KiB |

Flash 参数：`FLASH_TYPEPROGRAM_WORD`、`FLASH_SECTOR_11`、
`FLASH_BANK_1`、`FLASH_VOLTAGE_RANGE_3`；每次操作前
`HAL_FLASH_Unlock()`，完成后 `HAL_FLASH_Lock()`。

### 关键参数与调优

- 写入顺序 seq 先、value 后：`eeprom_store` 先写 `seq + 1`
  再写 `value`，断电时最坏只丢失最后一条的 value，
  `last_value` 读到 `0xFFFFFFFF` 而非随机数；若顺序颠倒，
  断电可能留下无 seq 的孤值，扫描会把它误认为有效记录。
- 满扇区擦除的数据丢失：`eeprom_find_next` 返回 0 时
  `eeprom_store` 整扇区擦除并重写魔数，全部历史记录丢失。
  256 条记录 × 每条 2 个 word = 512 个 word，`EEPROM_WORD_COUNT`
  为 256 时实际只存 127 条（word 0 为魔数）；容量规划应
  按 `EEPROM_WORD_COUNT / 2 - 1` 条计算。
- `eeprom_init` 的魔数检查：word 0 不为 `0x45504552` 时
  擦除重写，覆盖了“扇区从未初始化”与“魔数损坏”两种情况；
  若固件误写 Sector 11，魔数检查会把日志恢复为空。
- 返回值未校验：`HAL_FLASHEx_Erase` 与 `HAL_FLASH_Program`
  的返回值均未检查，擦除失败时 `eeprom_store` 仍会尝试
  写入，日志可能写坏；生产实现应校验返回值并在失败时
  重试或上报错误。
- 擦除耗时：128 KiB 扇区擦除约 100–200 ms，期间 Flash
  访问被锁；`eeprom_store` 满扇区擦除会阻塞主循环，
  实时场景应把擦除放到低优先级任务。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` / `last_value=`
（上电前保存的值），写入 12345 后 `after_store_seq=` /
`after_store_value=12345`，最后 `flash-eeprom done`；复位后
`last_value` 应仍为 12345。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 复位后 `last_value` 丢失 | 扇区擦除或魔数不匹配 | 检查 `eeprom_init` 与固件占用 |
| 写入后读回错误 | 编程未完成就读取 | 检查 `HAL_FLASH_Program` 返回值 |
| 日志突然清空 | 存储区写满触发擦除 | 满 127 条时擦除重写，属预期行为 |
| 擦除失败 | 电压范围/解锁问题 | 核对 `FLASH_VOLTAGE_RANGE_3` 与 Unlock |
| `last_seq` 不递增 | 扫描步进错误 | 确认每条记录占 2 个 word |

硬件行为 INCONCLUSIVE：未烧录、未验证擦除/编程持久性。

## 深度文档（Round 49）

### 原理

本页分析 `eeprom_last_value` 的扫描语义与断电一致性：
扫描从 word 1 开始，每次读 `seq`，若为 `0xFFFFFFFF`（擦除
态）即停止；否则读下一个 word 作为 `value` 并 `i++` 跳过，
循环里再 `i++` 前进到下一条记录——每条记录占 2 个 word。
`last_seq` / `last_value` 只在完整读到一对时更新，因此
半条记录（`seq` 已写、`value` 未写）会被当作最后一条，
`last_value` 读到 `0xFFFFFFFF` 而非随机数。`eeprom_store`
先写 `seq + 1` 再写 `value`，断电时最坏只丢失最后一条的
value；若顺序颠倒，断电可能留下无 seq 的孤值，扫描会
把它误认为有效记录。`eeprom_init` 的魔数检查把“扇区未
初始化”与“魔数损坏”统一处理为擦除重写。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 存储区 | Sector 11（0x080E0000） | 前 256 个 word，1 KiB |

Flash 参数：`FLASH_TYPEPROGRAM_WORD`、`FLASH_SECTOR_11`、
`FLASH_BANK_1`、`FLASH_VOLTAGE_RANGE_3`；每次操作前
`HAL_FLASH_Unlock()`，完成后 `HAL_FLASH_Lock()`。

### 关键参数与调优

- 容量边界：`EEPROM_WORD_COUNT = 256` 时 word 0 为魔数，
  可用 255 个 word，即 127 条记录（每条 2 个 word）；
  第 128 条写入时 `eeprom_find_next` 返回 0，触发整扇区
  擦除并重写魔数，全部历史丢失。容量规划应按
  `EEPROM_WORD_COUNT / 2 - 1` 条计算。
- 擦除耗时与阻塞：128 KiB 扇区擦除约 100–200 ms，
  期间 Flash 访问被锁；`eeprom_store` 满扇区擦除会阻塞
  主循环，实时场景应把擦除放到低优先级任务。
- 返回值未校验：`HAL_FLASHEx_Erase` 与 `HAL_FLASH_Program`
  的返回值均未检查，擦除失败时 `eeprom_store` 仍会尝试
  写入，日志可能写坏；生产实现应校验返回值并在失败时
  重试或上报错误。
- `flash_word` 的 `volatile` 读取：`*(volatile uint32_t *)`
  防止编译器把 Flash 读取缓存到寄存器，擦除/编程后
  立即读回才可靠。
- 擦写寿命：F4 Flash 擦写寿命约 10k 次，满 127 条记录
  擦一次扇区，约 1.27M 次写入才耗尽；频繁写入场景应
  评估寿命或改用外部 EEPROM。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` / `last_value=`
（上电前保存的值），写入 12345 后 `after_store_seq=` /
`after_store_value=12345`，最后 `flash-eeprom done`；复位后
`last_value` 应仍为 12345。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 复位后 `last_value` 丢失 | 扇区擦除或魔数不匹配 | 检查 `eeprom_init` 与固件占用 |
| 写入后读回错误 | 编程未完成就读取 | 检查 `HAL_FLASH_Program` 返回值 |
| 日志突然清空 | 存储区写满触发擦除 | 满 127 条时擦除重写，属预期行为 |
| 擦除失败 | 电压范围/解锁问题 | 核对 `FLASH_VOLTAGE_RANGE_3` 与 Unlock |
| `last_seq` 不递增 | 扫描步进错误 | 确认每条记录占 2 个 word |

硬件行为 INCONCLUSIVE：未烧录、未验证擦除/编程持久性。

## 深度文档（Round 50）

本页复盘存储区的耐久性、扇区隔离与写入成本：
记录以 word 为单位追加，每条都要先扫描找空位。

### 原理

存储区定义为 `EEPROM_BASE_ADDR 0x080E0000UL`、
`EEPROM_WORD_COUNT 256U`，即 Sector 11 的前
256 个 word。`stm32f407.ld` 把 FLASH 长度设为
`0x00100000`（1 MiB），Sector 11 留给存储区，
固件代码不进入该扇区。`eeprom_init` 每次上电
检查 word 0 是否为魔数 `EEPROM_MAGIC
0x45504552`；不匹配才擦除并写回魔数，正常
上电不擦除。擦除只针对 `FLASH_SECTOR_11`、
`FLASH_BANK_1`、`NbSectors = 1U`、
`FLASH_VOLTAGE_RANGE_3`。

`eeprom_store` 每次写入都要先扫描：
`eeprom_find_next` 从 word 1 找第一个
`0xFFFFFFFF`，`eeprom_last_value` 取最后一条
`(seq, value)`，再用 `FLASH_TYPEPROGRAM_WORD`
分两次编程 `seq + 1` 与 `value`。word 0 占
魔数，每条记录占 2 个 word，共 127 条；第
128 条写入时整扇区擦除并重写魔数，旧记录
全部丢失。`flash_program_word` 每次编程都
独立 `HAL_FLASH_Unlock` 后 `HAL_FLASH_Lock`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| 存储区 | Flash Sector 11 | 起始 `0x080E0000`，前 256 个 word |
| 擦除参数 | `FLASH_SECTOR_11` | `FLASH_BANK_1`，`FLASH_VOLTAGE_RANGE_3` |
| 编程类型 | `FLASH_TYPEPROGRAM_WORD` | 每条记录 2 个 word |

### 关键参数与调优

- 写入成本随日志长度线性增长：`eeprom_find_next`
  与 `eeprom_last_value` 都是 O(n) 扫描，
  `eeprom_store` 一次调用执行两次。缓存 `seq`
  与空位可降为常数，但断电后仍需开机扫描。
- 127 条写满才擦一次扇区。F4 Flash 擦除寿命
  约 10k 次，约 1.27M 次写入才耗尽；魔数损坏
  导致的每次上电擦除会快速消耗寿命。
- 每次上电都校验魔数：保证擦除后或魔数写坏
  时能重建存储区，代价是魔数异常时整扇区
  数据清零；只擦 `FLASH_SECTOR_11`，固件
  占用增长到该扇区时擦除会连同代码一起清掉。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` /
`last_value=`，写入 12345 后 `after_store_seq=` /
`after_store_value=12345`，最后 `flash-eeprom done`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 写入越慢越明显 | 每次写入执行两次 O(n) 扫描 | 缓存 `seq` 与空位，或限制记录数 |
| 上电后日志全清 | 魔数不匹配触发整扇区擦除 | 检查 word 0 的 `EEPROM_MAGIC` 写入 |
| 写满后数据突然消失 | 第 128 条触发扇区擦除 | 按 127 条容量规划，或扩到更多扇区 |
| 固件复位后无法启动 | 擦除波及 Sector 11 之外的代码 | 确认 `NbSectors = 1U` 与链接布局 |

硬件行为 INCONCLUSIVE：未烧录、未验证 Sector 11 隔离与 127 条记录的擦写寿命。
