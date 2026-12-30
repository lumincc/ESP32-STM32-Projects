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

## 深度文档（Round 51）

本页模拟日志增长与写放大：每次写入两次 O(n) 扫描，写满后整扇区擦除，断电时机决定半条记录留下的形态。

### 原理

存储区共 `EEPROM_WORD_COUNT` 为 256 个 word，word 0 存魔数
`EEPROM_MAGIC 0x45504552`，其余每条记录占 2 个 word
（`seq` 与 `value`），容量为 (256 - 1) / 2 = 127 条完整记录。
`eeprom_store` 每次写入执行两次线性扫描：`eeprom_find_next`
从 word 1 找第一个 `0xFFFFFFFF` 作为空位，`eeprom_last_value`
从 word 1 步进 2 读到第一个 `0xFFFFFFFF` 为止取最后一条
记录的 `seq`，再用 `FLASH_TYPEPROGRAM_WORD` 分两次编程
`seq + 1` 与 `value`。第 k 条写入时两次扫描各约 k 次迭代，
写入成本随日志长度线性增长；`main` 在写入前后各再调用
一次 `eeprom_last_value`，演示运行一共四次扫描。

写满 127 条后，下一次 `eeprom_find_next` 返回 0，
`eeprom_store` 进入擦除分支：擦除整个 `FLASH_SECTOR_11`
（128 KiB，`FLASH_BANK_1`，`NbSectors = 1U`，
`FLASH_VOLTAGE_RANGE_3`），重写魔数，把 `slot` 置为 1。
擦除后 `eeprom_last_value` 读到空扇区返回 `seq = 0`，
新记录序号从 1 重新开始，旧的 127 条记录一次性全部丢失。
这次写入的物理代价是擦除 128 KiB 再编程 8 字节，相对每次
普通写入的 8 字节编程，写放大约 16384 倍。擦除次数约等于
总写入次数除以 127。

`eeprom_init` 只在上电时检查 word 0 是否为魔数，不匹配才
擦除并重写魔数。正常上电不擦除，数据完整保留。魔数一旦
损坏，即使其余记录完好，上电也会整扇区擦除重建。断电时机
决定留下什么：编程顺序是先写 `seq` 再写 `value`，断在两步
之间时 `seq` 已更新而 `value` 的 word 仍为 `0xFFFFFFFF`，
`eeprom_last_value` 会读到 `last_value = 0xFFFFFFFF`
（打印为 4294967295），序号与值错位。断在擦除过程中时扇区
回到全 `0xFFFFFFFF`，魔数缺失，下一次上电重新 `eeprom_init`
擦除并写魔数，记录全部丢失。`flash_program_word` 每次编程
都独立 `HAL_FLASH_Unlock` 后 `HAL_FLASH_Lock`，
`HAL_FLASH_Program` 的返回值未被检查。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| 存储区 | Flash Sector 11 | 起始 `0x080E0000`，前 256 个 word |
| 擦除参数 | `FLASH_SECTOR_11` | `FLASH_BANK_1`，`NbSectors = 1` |
| 编程类型 | `FLASH_TYPEPROGRAM_WORD` | 每条记录 2 个 word |

### 关键参数与调优

- 容量模拟：写满 127 条需要约 127 次写入，每次两次扫描；总扫描迭代数随记录数平方增长。缓存 `seq` 与空位可把单次写入降为常数，但断电后仍需开机扫描重建。
- 写放大集中在第 128 条：擦除 128 KiB 只为写入 8 字节。记录数上限按 127 条规划，扩容应增加扇区数而非缩小格式。
- 序号在擦除后从 1 重启，不跨擦除单调递增。需要全局单调序号时要把序号单独存到另一个不随日志擦除的位置。
- `FLASH_VOLTAGE_RANGE_3` 适用于 3.3 V 典型供电。换电压范围前先确认供电与手册对应的范围，避免擦除失败。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` / `last_value=`，写入 12345 后 `after_store_seq=` / `after_store_value=12345`，最后 `flash-eeprom done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `after_store_value=4294967295` | 断电发生在 `seq` 与 `value` 两次编程之间 | 按 seq 先写、value 后写的顺序校验记录完整性 |
| 上电后日志全清 | word 0 魔数不匹配触发整扇区擦除 | 检查 `EEPROM_MAGIC` 的写入时机 |
| 第 128 条写入后旧记录全无 | 写满 127 条触发扇区擦除 | 按 127 条容量规划，或扩到更多扇区 |
| 写入越慢越明显 | 每次写入执行两次 O(n) 扫描 | 缓存 `seq` 与空位，或限制记录数 |
| 擦除后序号不连续 | 擦除后 `seq` 从 1 重启 | 需要全局单调序号时单独保存计数 |

硬件行为 INCONCLUSIVE：未烧录、未验证写满 127 条后的擦除成本与断电半记录行为。

## 深度文档（Round 52）

### 原理

本页讲上电行为与首次初始化。`main` 启动后第一
件事是 `eeprom_init()`，它只检查 `flash_word(0)`
是否等于 `EEPROM_MAGIC`（`0x45504552`，即
`"EEPR"`）。首次上电时扇区内容为擦除态
`0xFFFFFFFF`，不等于魔数，于是 `flash_erase_sector`
擦除 `FLASH_SECTOR_11`，再用
`FLASH_TYPEPROGRAM_WORD` 写回魔数。正常上电时
word 0 已是魔数，`eeprom_init` 什么都不写，
零擦除、零编程，全部记录原样保留。

初始化之后，`main` 先调用 `eeprom_last_value(&seq)`
读出 `last_seq` 与 `last_value`，打印
`flash-eeprom ready` 后的两行，再执行
`eeprom_store(12345U)`。`eeprom_store` 先用
`eeprom_find_next` 找第一个 `0xFFFFFFFF` 空槽，
再用 `eeprom_last_value` 取得上一序号，写
`seq + 1` 与 `value` 两个 word。随后 `main` 再次
调用 `eeprom_last_value` 打印 `after_store_seq=`
与 `after_store_value=`，证明本次运行内写入立
即被读回。`flash_program_word` 每次独立
`HAL_FLASH_Unlock` / `HAL_FLASH_Lock`。

复位只重启 CPU，Flash 内容不擦除，魔数与记录
全部保留，下一次上电直接恢复 `last_seq` /
`last_value`。整扇区擦除则把 128 KiB 全部回到
`0xFFFFFFFF`，魔数也随之消失，只能重写魔数，
序号从 1 重新开始，旧记录全部丢失。`eeprom_init`
与写满后的擦除分支共用这条路径。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| 存储区 | Flash Sector 11 | 起始 `0x080E0000`，前 256 个 word |
| 擦除参数 | `FLASH_SECTOR_11` | `FLASH_BANK_1`，`NbSectors = 1` |
| 编程类型 | `FLASH_TYPEPROGRAM_WORD` | 每条记录 2 个 word |

### 关键参数与调优

- 首次上电擦除是必需的，正常上电不擦除。魔数
  损坏时即使记录完好也会整扇区重建，这是
  `eeprom_init` 的唯一判据。
- `last_seq` / `last_value` 在任何写入前先读。
  写入后重读才能确认 `seq + 1` 与新值落盘。
- 擦除电压范围 `FLASH_VOLTAGE_RANGE_3` 对应
  3.3 V 典型供电。换供电前先确认范围匹配。
- 每次编程都独立解锁与上锁，`HAL_FLASH_Program`
  返回值未检查。编程失败时上电只靠魔数与
  `0xFFFFFFFF` 空槽扫描兜底。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` /
`last_value=`，写入 12345 后 `after_store_seq=` /
`after_store_value=12345`，最后 `flash-eeprom done`。
首次上电时 `last_seq=0`、`last_value=0`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 首次上电 `last_seq=0` | 扇区为擦除态，`eeprom_init` 刚写魔数 | 首次上电预期如此，复位后应读到上次记录 |
| 正常上电记录全清 | word 0 魔数不匹配触发整扇区擦除 | 检查 `EEPROM_MAGIC` 是否被误写 |
| 复位后 `last_value` 恢复 | Flash 非易失，复位不擦除 | 复位保留数据，整扇区擦除才清数据 |
| `after_store_value` 与写入值不符 | 写入后未重读，或 `seq` 与 `value` 写入顺序中断 | 写入后重读 `eeprom_last_value` 并核对序号 |

硬件行为 INCONCLUSIVE：未烧录、未验证首次上电初始化、正常上电零写入与复位保留数据的实际行为。

## 深度文档（Round 53）

### 原理

本页讲记录布局与最后值扫描。存储区从
`EEPROM_BASE_ADDR`（`0x080E0000`）起用前
256 个 word，`EEPROM_WORD_COUNT` 为 256。
word 0 存魔数 `EEPROM_MAGIC`（`0x45504552`），
记录从 word 1 起成对存放：每个记录是
`(seq, value)` 两个 word，seq 在前、value
在后。`eeprom_find_next` 从 `i = 1` 开始
逐 word 扫描，返回第一个读数为 `0xFFFFFFFF`
（擦除态）的下标，全部非空时返回 0 表示写满。
`eeprom_last_value` 同样从 word 1 开始，
读 `seq`，若为 `0xFFFFFFFF` 则停止；否则
把 `last_seq` 与 `flash_word(i + 1U)` 的
value 记下，再 `i++` 后由循环再加 1，
每次步进 2 个 word。步进 2 保持扫描始终
落在 seq 槽位上，不会把 value 误读为 seq。

`eeprom_store` 的顺序是先 `eeprom_find_next`
定槽位，再用 `eeprom_last_value(&seq)` 取
上一序号，写 `seq + 1` 到槽位、写 value 到
槽位加 1。序号因此每存一次递增 1，与槽位
位置无关。若写入在 seq 编程后、value 编程
前断电，该槽位留下一个新 seq 与擦除态的
value：`eeprom_last_value` 读到 seq 非擦除，
会把 `0xFFFFFFFF` 当作 value 返回；而
`eeprom_find_next` 逐 word 扫描会把 value
槽位本身当作下一个空槽，下一次写入把新
seq 写进 value 位置，配对对齐随之破坏。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| 存储区 | Flash Sector 11 | 起始 `0x080E0000`，前 256 个 word |
| 编程类型 | `FLASH_TYPEPROGRAM_WORD` | 每条记录 2 个 word |
| 擦除参数 | `FLASH_SECTOR_11` | `FLASH_BANK_1`，`FLASH_VOLTAGE_RANGE_3` |

### 关键参数与调优

- `eeprom_last_value` 步进 2，`eeprom_find_next`
  步进 1 并依赖配对对齐。任何破坏对齐的
  写入都会让两者的结果互相矛盾。
- 256 个 word 中 word 0 占魔数，理论上容纳
  127 个完整记录（word 1 到 254）。写满后
  `eeprom_store` 擦除整扇区并重写魔数，
  序号从 1 重新开始。
- `eeprom_store` 先写 seq、后写 value。
  需要抗断电时应先写 value 再写 seq，
  或在读回时校验 value 是否为擦除态。
- `flash_program_word` 每次独立解锁与上锁，
  `HAL_FLASH_Program` 的返回值未检查。
  编程失败时只靠魔数与空槽扫描兜底。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` /
`last_value=`，写入 12345 后 `after_store_seq=`
递增 1、`after_store_value=12345`，最后
`flash-eeprom done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `last_value` 读出 `4294967295` | 断电撕裂写入，seq 已写而 value 仍为擦除态 | 读回时校验 value 是否为 `0xFFFFFFFF` |
| 下一次写入后序号与值错位 | `eeprom_find_next` 把撕裂记录的 value 槽当作空槽 | 扫描按记录对齐，或先写 value 再写 seq |
| 序号不递增 | `eeprom_last_value` 读到的上一 seq 错误 | 确认扫描步进为 2 且停在第一个擦除 seq 处 |
| 写满后旧记录全部消失 | 满 256 个 word 触发整扇区擦除 | 预期行为；需要保留历史时扩大存储区 |

硬件行为 INCONCLUSIVE：未烧录、未验证 (seq, value) 配对扫描、断电撕裂写入后的空槽误判与序号递增行为。

## 深度文档（Round 54）

### 原理

本页讲解锁 / 上锁纪律与 `HAL_FLASH_Program`
语义。`flash_program_word` 与
`flash_erase_sector` 每次操作都执行
`HAL_FLASH_Unlock`，做完后无条件
`HAL_FLASH_Lock`。上锁把 Flash 恢复为写保护
状态，之后未经解锁的编程与擦除请求都会被
拒绝；解锁把保护暂时放开，允许本次操作。
两个辅助函数都不检查返回值：`HAL_FLASH_Unlock`、
`HAL_FLASH_Program`、`HAL_FLASHEx_Erase` 与
`HAL_FLASH_Lock` 的返回状态一律未被读取，
调用方无法区分成功与失败。

`HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, ...)`
每次只编程一个 32 位 word，地址为
`EEPROM_BASE_ADDR + index * 4U`，天然 4 字节
对齐。Flash 编程只能把位从 1 写成 0，未擦除
的 word 无法直接重写，改写必须先擦除所在
扇区。`flash_erase_sector` 用
`HAL_FLASHEx_Erase(&erase, &sector_error)` 擦除
`FLASH_SECTOR_11`，`NbSectors` 为 1，范围只
限这一个扇区，`FLASH_BANK_1` 与
`FLASH_VOLTAGE_RANGE_3` 选定擦除档位。

`sector_error` 是 `flash_erase_sector` 内的
局部 `uint32_t`，以指针传入擦除函数后从未
被读取。擦除失败时该变量可能记录出错扇区，
但函数不检查它，也不把 `HAL_FLASHEx_Erase`
的返回状态传回 `eeprom_init` 或 `eeprom_store`。
每个记录由两次独立的解锁 / 编程 / 上锁组成，
seq 与 value 各走一遍完整流程。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| 存储区 | Flash Sector 11 | 起始 `0x080E0000`，前 256 个 word |
| 编程类型 | `FLASH_TYPEPROGRAM_WORD` | 每次一个 32 位 word |
| 擦除参数 | `FLASH_SECTOR_11` | `FLASH_BANK_1`，`NbSectors = 1`，`FLASH_VOLTAGE_RANGE_3` |

### 关键参数与调优

- 每次编程或擦除都成对解锁与上锁，不要把
  上锁推迟到批量操作结束。批量期间 Flash
  处于解锁状态，任何中断里的写操作都可能
  落进存储区。
- 漏掉 `HAL_FLASH_Unlock` 时编程与擦除静默
  失败：调用返回错误但无人检查，`eeprom_init`
  仍按魔数已写入继续运行。改辅助函数时先
  检查返回值。
- `FLASH_TYPEPROGRAM_WORD` 只写一个 word。
  需要写字节或半字时须改编程类型并保持
  地址对齐，地址步长仍按 4 字节 word 计算。
- `sector_error` 未被读取。擦除后应检查该
  变量与 `HAL_FLASHEx_Erase` 的返回状态，
  再写入魔数，否则擦除失败会被当作成功。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` /
`last_value=`，写入 12345 后 `after_store_seq=`
递增 1、`after_store_value=12345`，最后
`flash-eeprom done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 魔数写入后仍读到 `0xFFFFFFFF` | 漏掉 `HAL_FLASH_Unlock`，编程被锁拒绝且无人检查 | 恢复解锁 / 上锁成对调用并检查返回值 |
| 擦除后旧数据仍在 | `sector_error` 未检查，擦除失败被当作成功 | 读取 `sector_error` 与擦除返回状态 |
| 重写已有 word 无效 | 未擦除直接编程，位只能从 1 写成 0 | 先擦除整扇区再编程 |
| 上锁后中断里写入成功 | 上锁被推迟，Flash 处于解锁状态 | 每次操作后立即 `HAL_FLASH_Lock` |

硬件行为 INCONCLUSIVE：未烧录、未验证解锁 / 上锁成对纪律、`HAL_FLASH_Program` 单 word 编程与 `sector_error` 未检查时擦除失败的硬件行为。

## 深度文档（Round 55）

### 原理

本页讲 `eeprom_store` 的流程与序号获取。
函数先调 `eeprom_find_next`：从索引 1 扫描
`EEPROM_WORD_COUNT` 即 256 个 word，返回
第一个读数为 `0xFFFFFFFF` 的索引，未找到
时返回 0。`slot == 0U` 表示日志已满，先
`flash_erase_sector` 擦除 `FLASH_SECTOR_11`，
再 `flash_program_word(0U, EEPROM_MAGIC)`
重写魔数 `0x45504552`，把 `slot` 置为 1。
随后执行 `(void)eeprom_last_value(&seq)` 读
出上一条序号，再以
`flash_program_word(slot, seq + 1U)` 与
`flash_program_word(slot + 1U, value)` 写入
新的一对记录。`eeprom_last_value` 按步长 2
扫描，`seq` 取自 `flash_word(i)`，
`last_value` 取自 `flash_word(i + 1U)`，
遇到 `0xFFFFFFFF` 停止。

序号读取必须先于两写。读取时新记录尚未
落盘，`seq + 1U` 恰好比最后一条大 1；若
先写序号再读，扫描会把刚写入的记录算作
最后一条，单调递增的性质随之破坏。日志
写满时擦除在序号读取之前，`eeprom_last_value`
遇到第一个擦除 word 返回 `seq` 为 0，首条
新记录的序号重新从 1 开始，全部历史记录
一并消失。各返回值都没有被检查：
`eeprom_last_value` 以 `(void)` 丢弃，
`HAL_FLASH_Program` 与 `HAL_FLASHEx_Erase`
的返回状态同样未被读取。擦除失败时
`slot` 仍被置为 1，后续编程落在未擦除的
旧记录上，写入静默无效。`slot` 上限为
255 时 `slot + 1U` 可达 256，超出 256 个
word 窗口，代码没有对这一边界做检查。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| 存储区 | Flash Sector 11 | 起始 `0x080E0000`，前 256 个 word，魔数 `0x45504552` |
| 编程类型 | `FLASH_TYPEPROGRAM_WORD` | 每次一个 32 位 word，`EEPROM_BASE_ADDR + index * 4U` |
| 擦除参数 | `FLASH_SECTOR_11` | `FLASH_BANK_1`，`NbSectors = 1`，`FLASH_VOLTAGE_RANGE_3` |

### 关键参数与调优

- 保持 `eeprom_last_value` 在两写之前。
  序号读取与两写之间的任何交换都会
  让 `seq + 1U` 建立在未提交或自身
  记录之上，`after_store_seq` 的递增
  关系随之失效。
- 满日志分支的顺序为擦除、写魔数、
  `slot = 1U`、读序号。把读序号移到
  擦除之前会保留旧序号，但新记录会
  与擦除后的存储区状态脱节。
- `slot + 1U` 应保持在
  `EEPROM_WORD_COUNT` 之内。把
  `eeprom_find_next` 的扫描上限留出
  一个 word，或在写入前检查上界。
- 检查 `HAL_FLASH_Program` 与
  `HAL_FLASHEx_Erase` 的返回状态后再
  推进流程。当前 `(void)` 丢弃与未读
  的 `sector_error` 让擦除失败与
  `slot = 1U` 的赋值一起被当作成功。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` /
`last_value=`，写入 12345 后 `after_store_seq=`
递增 1、`after_store_value=12345`，最后
`flash-eeprom done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `after_store_seq` 不递增 1 | 序号读取在两写之后，扫描读到自身记录 | 把 `eeprom_last_value` 放回两写之前 |
| 满日志后序号从旧值继续 | 读序号发生在擦除之前，旧序号未被清零 | 保持擦除在读序号之前，序号随擦除归零 |
| 写满后旧数据仍在 `slot = 1` | 擦除失败未被检查，`slot` 仍被置为 1 | 读取 `sector_error` 与擦除返回状态后再写魔数 |
| 值写到窗口外一个 word | `slot` 为 255 时 `slot + 1U` 达 256 | 给 `slot + 1U` 加上界检查 |

硬件行为 INCONCLUSIVE：未烧录、未验证 `eeprom_store` 先读序号后两写、满日志擦除后序号归零与 `slot + 1U` 越出 256 word 窗口的硬件行为。

## 深度文档（Round 56）

### 原理

本页讲主流程与持久化证明。`main`
依次执行 `HAL_Init`、`uart_init` 与
`eeprom_init`，然后调用一次
`eeprom_last_value(&seq)` 打印
`last_seq=` 与 `last_value=`。接着
`eeprom_store(12345U)` 写入新记录，
`main` 再次调用 `eeprom_last_value`
打印 `after_store_seq=` 与
`after_store_value=`，最后打印
`flash-eeprom done` 并进入空闲循环。
第二次读取重新扫描 Flash，不是
缓存：`eeprom_last_value` 从 word 1
逐对读取 `(seq, value)`，遇到
`0xFFFFFFFF` 擦除位即停，返回最后
一条有效记录。`after_store_value=12345`
因此证明写回已经落进 Flash 并被
重新读出。

`eeprom_init` 只在
`flash_word(0) != EEPROM_MAGIC`
（`0x45504552`）时擦除 Sector 11
并写回魔数。首次上电时存储区处于
擦除态，word 0 读作 `0xFFFFFFFF`，
初始化擦除后写魔数，`last_value`
扫描在 word 1 即停，打印
`last_seq=000000000` 与
`last_value=000000000`。此后复位
时魔数匹配，`eeprom_init` 不擦除，
上次写入的记录仍在，`last_value`
读回上一轮的序号与值。Flash 的
非易失性由存储介质本身提供，
代码只负责魔数门控与追加写入。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1，阻塞打印序号与值 |
| 存储区 | Flash Sector 11 | 起始 `0x080E0000`，前 256 个 word，魔数 `0x45504552` |
| 编程类型 | `FLASH_TYPEPROGRAM_WORD` | 每次一个 32 位 word，`EEPROM_BASE_ADDR + index * 4U` |
| 擦除参数 | `FLASH_SECTOR_11` | `FLASH_BANK_1`，`NbSectors = 1`，`FLASH_VOLTAGE_RANGE_3` |

### 关键参数与调优

- 保持 `eeprom_init` 在第一次
  `eeprom_last_value` 之前。初始化
  负责在魔数缺失时建立干净区，
  读回结果才有确定的首轮语义。
- `eeprom_store` 先找第一个
  `0xFFFFFFFF` 空槽，再读当前序号，
  然后写 `seq + 1U` 与值。读序号与
  两次编程的顺序不可交换。
- 证明写入时用 `after_store_*` 而
  不是写入返回值。`eeprom_store`
  不返回状态，重新扫描读回才是
  对 Flash 实际内容的检验。
- 复位后验证持久化时，看
  `last_seq=` 与 `last_value=` 是否
  等于上一轮的 `after_store_*`。
  两组数值一致才说明魔数门控
  没有触发擦除。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=`
/ `last_value=`，写入 12345 后
`after_store_seq=` 递增 1、
`after_store_value=12345`，最后
`flash-eeprom done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 首次上电 `last_seq` 与 `last_value` 均为 0 | 存储区擦除态，魔数缺失触发初始化，扫描在 word 1 即停 | 属于首次上电的预期结果，写一次后复位再看 |
| 复位后 `last_value` 丢失 | word 0 魔数不匹配，`eeprom_init` 擦除了整个 Sector 11 | 核对魔数写入是否成功，擦除只应在魔数缺失时发生 |
| `after_store_value` 不是 12345 | 第二次 `eeprom_last_value` 读到的是旧记录，写入未落到空槽 | 核对 `eeprom_find_next` 的空槽判定与两写顺序 |
| `after_store_seq` 未递增 1 | 序号读取在两写之后，扫描读到了自身新记录 | 把 `eeprom_last_value` 放回两写之前 |

硬件行为 INCONCLUSIVE：未烧录、未验证魔数匹配时复位不擦除、复位后 `last_seq` 与 `last_value` 读回上一轮 `after_store_*`、以及 `after_store_value=12345` 由重新扫描 Flash 证明的硬件行为。

## 深度文档（Round 58）

### 原理

本页讲 Flash 字的地址换算与魔数门控。存储区基址是`EEPROM_BASE_ADDR`即`0x080E0000UL`，容量为`EEPROM_WORD_COUNT`
即 256 个字。读取函数`flash_word(index)`返回`*(volatile uint32_t *)(EEPROM_BASE_ADDR + index * 4U)`：下标乘 4
换算成字节偏移，`volatile`防止编译器把重复读取缓存成旧值。例如 word1在`0x080E0004`，word 255在 `0x080E03FC`。
编程函数`flash_program_word`先`HAL_FLASH_Unlock()`，再以`FLASH_TYPEPROGRAM_WORD`向
`EEPROM_BASE_ADDR + index * 4U`写一个字，最后`HAL_FLASH_Lock()`。

word 0 保留给魔数`EEPROM_MAGIC` 即`0x45504552UL`，注释标注为`"EEPR"`。`eeprom_init` 先读`flash_word(0)`，
不等于魔数时擦除整个 Sector11并写回魔数。擦除用`FLASH_TYPEERASE_SECTORS`，`FLASH_BANK_1`，`FLASH_SECTOR_11`，
`NbSectors = 1U`，电压范围`FLASH_VOLTAGE_RANGE_3`，同样在解锁与上锁之间执行。魔数匹配时不擦除，历史记录得以保留
。

追加记录的空槽搜索 `eeprom_find_next`从 `i = 1U` 开始，不检查 word0。对每个 `i` 读`flash_word(i)`，等于擦除态
`0xFFFFFFFFUL`时返回该下标；扫完256 个字都未找到时返回`0U`表示已满。`eeprom_store`先找空槽，槽为`0U`
时擦除并重写魔数、把槽重置为`1U`，再读当前序号，写 `seq + 1U`到槽、写值到`slot + 1U`。`eeprom_last_value`也从
`i = 1U`开始，按两字一组扫描：先读序号，等于`0xFFFFFFFFUL` 时停止，再读`i+1U`的值，然后 `i++`
配合循环自增跳过两字。主循环先打印`last_seq=`与`last_value=`，写入`12345U`后重新扫描打印 `after_store_*`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| FLASH Sector 11 | 模拟 EEPROM 区 | 基址 `0x080E0000`，256 个字，`FLASH_BANK_1` |
| 编程类型 | 字编程 | `FLASH_TYPEPROGRAM_WORD`，电压范围 3 |

### 关键参数与调优

- `flash_word` 的地址是基址加`index * 4U`。下标是字序号，偏移是字节数，两者不能混用。
- `volatile` 读回是写入证明的前提。`eeprom_store`后重新扫描读到的`after_store_*` 才能反映 Flash实际内容。
- `eeprom_find_next`从 `i = 1U` 起步，word 0 只存魔数。把起点改成 0会把魔数当作空槽判定依据。
- `print_u32` 固定输出 9 位零填充数字加换行，共10 字节，`last_seq`与`last_value`的格式不受数值大小影响。
-擦除只在魔数不匹配或存储已满时发生。两写顺序是序号在前、值在后，读序号在两写之前。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` / `last_value=`，写入 12345后`after_store_seq=` 递增 1、
`after_store_value=12345`，最后`flash-eeprom done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 首次上电两组数值均为 0 | 擦除态下魔数缺失，初始化擦除并写魔数，扫描在 word 1 即停 | 属于首次上电预期，写一次后复位再看 |
| 复位后记录丢失 | word 0 魔数不匹配，`eeprom_init` 擦除了 Sector 11 | 核对魔数写入，擦除只应在魔数缺失时发生 |
| `after_store_value` 不是 12345 | 重新扫描读到旧记录，写入未落到空槽 | 核对 `eeprom_find_next` 的 `0xFFFFFFFF` 判定与两写顺序 |
| 读回的值总是旧值 | `flash_word` 读被编译器缓存，`volatile` 丢失 | 恢复 `*(volatile uint32_t *)` 的读回方式 |
| 空槽搜索返回 0 后记录错位 | 已满时未擦除并重写魔数，槽未重置为 1 | 保持 `slot == 0U` 时的擦除与 `slot = 1U` |

硬件行为 INCONCLUSIVE：未烧录、未验证 `flash_word` 按`EEPROM_BASE_ADDR + index * 4U` 的 `volatile`读回、魔数
`0x45504552` 在word 0 的门控、以及`eeprom_find_next` 从 `i = 1` 找首个 `0xFFFFFFFF`空槽后写入 12345的硬件行为。

## 深度文档（Round 60）

### 原理

本页讲记录配对与序号的来源。存储区从 word 1 起按两字一组存放记录：
先写序号，再写值。`eeprom_store` 先调 `eeprom_find_next` 找首个
`0xFFFFFFFF` 空槽，再调 `eeprom_last_value(&seq)` 读出上一条记录的
序号，最后写 `seq + 1U` 到槽、写 `value` 到 `slot + 1U`。序号不来自
计数器变量，而是每次从 Flash 现场扫描得到的 `last_seq`，因此复位后
仍能续上。`eeprom_last_value` 从 `i = 1U` 起扫描：读 `flash_word(i)`
作序号，等于 `0xFFFFFFFFUL` 时停止；否则 `last_value = flash_word(i + 1U)`，
再 `i++` 配合循环自增跳过两字。`seq_out` 为 `NULL` 时不回写。

边界在 `slot` 取到 255 时出现。`eeprom_find_next` 的循环条件是
`i < EEPROM_WORD_COUNT` 即 `i < 256U`，它可以返回 255；此时
`eeprom_store` 写 `slot + 1U` 即 word 256，地址是
`EEPROM_BASE_ADDR + 256U * 4U`，落在 `EEPROM_WORD_COUNT` 的 256 字
窗口之外但仍在 Sector 11 内。`eeprom_last_value` 的 `flash_word(i + 1U)`
在 `i` 取到 255 时同样读 word 256。两处都依赖扇区本身比窗口大，
而不是窗口内的配对完整性。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| FLASH Sector 11 | 模拟 EEPROM 区 | 基址 `0x080E0000`，256 个字，`FLASH_BANK_1` |
| 编程类型 | 字编程 | `FLASH_TYPEPROGRAM_WORD`，电压范围 3 |

### 关键参数与调优

- `EEPROM_WORD_COUNT` 为 256，word 0 存魔数 `0x45504552UL`，记录区
  为 word 1 至 255 的两字对；255 个字只能排下 127 对完整记录，
  第 128 对需用到 word 256。
- `eeprom_store` 的两写顺序是序号在前、值在后。断电若落在两写之间，
  扫描会读到新序号配上旧的 `0xFFFFFFFF` 值。
- `flash_word` 用 `*(volatile uint32_t *)` 读回，防止编译器把重复
  读取缓存成旧值；`flash_program_word` 每次都在解锁与上锁之间编程。
- `print_u32` 固定输出 9 位零填充数字加换行，共 10 字节。`last_seq`
  与 `last_value` 的格式不受数值大小影响。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` / `last_value=`，写入 12345
后 `after_store_seq=` 递增 1、`after_store_value=12345`，最后
`flash-eeprom done`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 首次上电两组数值均为 0 | 擦除态下魔数缺失，初始化擦除并写魔数，扫描在 word 1 即停 | 属于首次上电预期，写一次后复位再看 |
| `after_store_value` 不是 12345 | 重新扫描读到旧记录，写入未落到空槽 | 核对 `eeprom_find_next` 的 `0xFFFFFFFF` 判定与两写顺序 |
| 读回的值总是旧值 | `flash_word` 读被编译器缓存，`volatile` 丢失 | 恢复 `*(volatile uint32_t *)` 的读回方式 |
| 满槽后新记录覆盖旧记录 | `slot == 0U` 时未擦除并重写魔数，槽未重置为 1 | 保持 `slot == 0U` 时的擦除与 `slot = 1U` |
| 序号不连续 | `eeprom_store` 在写之前未读 `eeprom_last_value` | 保持先读 `seq`、再写 `seq + 1U` 的顺序 |

构建 VERIFIED（Round 39）。硬件行为 INCONCLUSIVE：未烧录、未验证
序号与值按两字配对写入、`seq` 从现场扫描而非计数器续上、以及
`slot` 取到 255 时 `slot + 1U` 越过 256 字窗口的硬件行为。

## 深度文档（Round 61）

### 原理

本页讲解锁窗口与未检查的返回值。`flash_program_word` 每次都
走 `HAL_FLASH_Unlock()`、`HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, ...)`、
`HAL_FLASH_Lock()` 一轮，`HAL_FLASH_Program` 的返回值不检查。
`flash_erase_sector` 同样在解锁与上锁之间调 `HAL_FLASHEx_Erase`，
`sector_error` 传入后从不读取，擦除返回值也不检查。`eeprom_store`
写序号与写值是两次独立的 `flash_program_word`，两次解锁窗口
之间断电会留下新序号配旧值的半条记录。

`eeprom_init` 只在 `flash_word(0)` 不等于魔数 `0x45504552UL`
时擦除扇区并写回魔数，魔数正确时不做任何写入。`flash_word`
用 `*(volatile uint32_t *)` 读回，防止编译器缓存重复读取。
`main` 先读一次 `eeprom_last_value(&seq)` 打印 `last_seq=` 与
`last_value=`，再 `eeprom_store(12345U)`，最后重新扫描打印
`after_store_seq=` 与 `after_store_value=`。`uart_init` 在
`main.c` 里先配 PA2 / PA3 再调 `HAL_UART_Init`；`HAL_UART_MspInit`
只使能 `USART2` 与 `GPIOA` 时钟，本例没有中断与 DMA。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| FLASH Sector 11 | 模拟 EEPROM 区 | 基址 `0x080E0000`，256 个字，`FLASH_BANK_1` |
| 编程类型 | 字编程 | `FLASH_TYPEPROGRAM_WORD`，电压范围 3 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |

### 关键参数与调优

- `EEPROM_WORD_COUNT` 为 256，word 0 存魔数，记录区为 word 1
  起的两字对。`eeprom_find_next` 找不到 `0xFFFFFFFF` 时返回 0，
  `eeprom_store` 随即擦除整扇区并重写魔数，`slot` 重置为 1。
- 每次记录写两次字、两次解锁。合并成一次编程会改变断电时
  半条记录的形态，当前设计靠下次扫描的 `0xFFFFFFFF` 判定收敛。
- `print_u32` 固定输出 9 位零填充数字加换行，共 10 字节；
  `last_seq=` 与 `last_value=` 的格式不受数值大小影响。
- `flash_erase_sector` 的 `sector_error` 与两个 HAL 返回值均未
  检查，擦除或编程失败时 `main` 仍会继续打印读回结果。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` / `last_value=`，
写入 12345 后 `after_store_seq=` 递增 1、`after_store_value=12345`，
最后 `flash-eeprom done`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 首次上电两组数值均为 0 | 魔数缺失，初始化擦除并写魔数，扫描在 word 1 即停 | 属于首次上电预期，写一次后复位再看 |
| `after_store_value` 不是 12345 | 编程失败未被发现，`HAL_FLASH_Program` 返回值未检查 | 检查编程返回值与解锁窗口顺序 |
| 擦除后仍读到旧记录 | `sector_error` 未读、擦除失败未处理 | 检查 `HAL_FLASHEx_Erase` 返回值与扇区号 |
| 序号与值错位 | 两次 `flash_program_word` 之间断电，半条记录留下 | 保持先写序号再写值的顺序，扫描时以 `0xFFFFFFFF` 判空 |
| 读回值总是旧值 | `flash_word` 的 `volatile` 读回被改成普通指针 | 恢复 `*(volatile uint32_t *)` 的读回方式 |

构建 VERIFIED（Round 39）。硬件行为 INCONCLUSIVE：未烧录、未验证
每次字编程独立解锁与上锁的硬件行为、`sector_error` 与编程
返回值未检查时擦除与写入失败的实际表现、以及两次读回之间
`eeprom_store(12345U)` 的硬件行为。

## 深度文档（Round 62）

### 原理

本页讲读回扫描的终止条件与半条记录的读法。`eeprom_last_value`
从 `i = 1U` 起扫描：读 `flash_word(i)` 作序号，等于 `0xFFFFFFFFUL`
时立即停止；否则取 `last_value = flash_word(i + 1U)`，在循环内
`i++` 再叠加循环自增，跳过值字后继续下一对。扫描只有两种终止：
遇到擦除态哨兵，或 `i` 走到 `EEPROM_WORD_COUNT` 上限。无哨兵时
最后一对的 `flash_word(i + 1U)` 会读到 word 256，超出 256 字窗口
但仍在 Sector 11 内。`seq_out` 为 `NULL` 时不回写序号，返回值仍是
`last_value`。半条记录时序号已写、值仍为 `0xFFFFFFFFUL`，扫描会
把 `0xFFFFFFFFUL` 当作值并继续前进；`eeprom_find_next` 从 word 1
找首个 `0xFFFFFFFFUL` 时会停在该值字位置，下一次存储把新序号写
到值字位置，配对随之错位。`main` 两次调用 `eeprom_last_value`，
每次都从 Flash 现场重扫，不保留缓存序号。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| FLASH Sector 11 | 模拟 EEPROM 区 | 基址 `0x080E0000`，256 个字，`FLASH_BANK_1` |
| 编程类型 | 字编程 | `FLASH_TYPEPROGRAM_WORD`，电压范围 3 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |

### 关键参数与调优

- `EEPROM_WORD_COUNT` 为 256，word 0 存魔数 `0x45504552UL`，
  记录从 word 1 起按两字一对排列；255 个可用字排不下 128 对完整记录。
- `eeprom_last_value` 的内层 `i++` 与循环自增共同实现两字步进，
  删除内层 `i++` 会把值字当作下一条序号读出。
- `print_u32` 固定输出 9 位零填充数字加换行，共 10 字节；
  `last_seq=` 与 `last_value=` 的格式不受数值大小影响。
- `eeprom_init` 只在魔数不符时擦除并写魔数；`eeprom_store` 在
  找不到空槽时擦除整扇区并把 `slot` 重置为 1。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` / `last_value=`，
写入 12345 后 `after_store_seq=` 递增 1、`after_store_value=12345`，
最后 `flash-eeprom done`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 序号与值错位 | 半条记录留下，`eeprom_find_next` 停在未写的值字 | 保持先写序号再写值，扫描以 `0xFFFFFFFF` 判空 |
| 读回值显示 `4294967295` | 半条记录的值字仍为擦除态，扫描未停止 | 核对扫描遇哨兵即停的判定位置 |
| 无哨兵时读到窗口外数据 | 最后一对 `flash_word(i + 1U)` 读 word 256 | 确认该地址仍在 Sector 11 内再评估窗口边界 |
| 序号读回为旧值 | 传入 `NULL` 的 `seq_out` 被写回 | 保持 `seq_out != NULL` 守卫后再赋值 |

构建 VERIFIED（Round 39）。硬件行为 INCONCLUSIVE：未烧录、未验证
两字步进扫描遇擦除态哨兵停止的硬件行为、无哨兵时读 word 256
的边界表现、以及半条记录时 `eeprom_find_next` 停在值字位置的硬件行为。

## 深度文档（Round 63）

### 原理

本页讲字地址算术与扇区窗口。`flash_word(i)` 直接以
`*(volatile uint32_t *)(EEPROM_BASE_ADDR + i * 4U)` 读回，基址
`EEPROM_BASE_ADDR` 为 `0x080E0000UL`，每个字按 4 字节步进。
`EEPROM_WORD_COUNT` 为 256，窗口覆盖 `0x080E0000` 至
`0x080E03FC`（word 255），共 1024 字节；word 0 存魔数
`EEPROM_MAGIC`（`0x45504552UL`），记录从 word 1 起按两字一对
排列，word 1 至 254 最多排 127 对完整记录，word 255 是奇数余字。
`eeprom_find_next` 只扫描 `i = 1U` 至 `255` 找首个 `0xFFFFFFFFUL`，
`eeprom_last_value` 读 `i + 1U` 取值字时 `i = 255` 会读到 word 256
（`0x080E0400`），该地址仍在 Sector 11（128 KiB）内。擦除走
`FLASH_BANK_1`、Sector 11、单扇区、`FLASH_VOLTAGE_RANGE_3`；
编程走 `FLASH_TYPEPROGRAM_WORD`，每次字编程独立解锁、上锁。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| FLASH Sector 11 | 模拟 EEPROM 区 | 基址 `0x080E0000`，256 个字，`FLASH_BANK_1` |
| 编程类型 | 字编程 | `FLASH_TYPEPROGRAM_WORD`，电压范围 3 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |

### 关键参数与调优

- 地址步进固定 4 字节，`flash_word(i)` 的下标与字节地址由
  `i * 4U` 决定；`EEPROM_WORD_COUNT` 为 256 时窗口恰为 1024
  字节，超出窗口的下标仍按同一公式落进 Sector 11。
- 找空槽只扫到 word 255，`slot` 最大为 255，此时
  `eeprom_store` 写 `slot + 1U` 即 word 256，仍在扇区内。
- 记录区 word 1 至 254 排满 127 对后，word 255 仍可被
  `eeprom_find_next` 选中，配对的第二字落在窗口外。
- 魔数占 word 0，扫描与找空槽都从 word 1 起，word 0 不参与
  记录；`flash_word` 用 `volatile` 读回防止重复读取被缓存。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，`last_seq=` / `last_value=`，
写入 12345 后 `after_store_seq=` 递增 1、`after_store_value=12345`，
最后 `flash-eeprom done`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 读回落在窗口外地址 | 扫描无哨兵时 `i + 1U` 读到 word 256 | 确认 `0x080E0400` 仍在 Sector 11 内再评估窗口边界 |
| 新记录写到 word 256 | `slot` 取到 255，`slot + 1U` 越过 256 字窗口 | 保持找空槽上限 `i < 256U`，确认扇区内越界行为 |
| 魔数被记录覆盖 | 扫描或找空槽从 word 0 起步 | 保持两处都从 word 1 起，word 0 只存魔数 |
| 读回值总是旧值 | `flash_word` 的 `volatile` 读回被改成普通指针 | 恢复 `*(volatile uint32_t *)` 的读回方式 |

构建 VERIFIED（Round 39）。
硬件行为 INCONCLUSIVE：未烧录、未验证字地址 `i * 4U` 步进下 word 255 与 word 256 边界的硬件行为、word 1 至 254 最多 127 对完整记录的硬件行为、以及 Sector 11 单扇区擦除与字编程的硬件行为。

## 深度文档（Round 64）

### 原理

本页讲追加日志的写入语义与序号推导。存储区是
Sector 11 的前 256 个字，`EEPROM_BASE_ADDR` 为
`0x080E0000UL`，word 0 存魔数 `EEPROM_MAGIC`
`0x45504552UL`（`"EEPR"`）。`eeprom_find_next` 从
word 1 找第一个仍为 `0xFFFFFFFFUL` 的已擦除槽，
找不到返回 `0U` 表示写满。`eeprom_store` 先用
`eeprom_last_value(&seq)` 取上一条记录的序号，
再写 `slot` 处 `seq + 1U`、`slot + 1U` 处新值；
没有历史记录时 `seq` 为 0，第一条序号写为 1。

擦除只发生在两处：`eeprom_init` 发现 word 0 魔数
不符时擦除整个扇区并重写魔数；`eeprom_store` 找
不到空槽时擦除扇区、重写魔数并从 word 1 重新写入。
`flash_program_word` 只用 `FLASH_TYPEPROGRAM_WORD`
编程单个字，每次写都先 `HAL_FLASH_Unlock`、后
`HAL_FLASH_Lock`。擦除用 `FLASH_TYPEERASE_SECTORS`、
`FLASH_BANK_1`、`FLASH_SECTOR_11`、1 个扇区、
`FLASH_VOLTAGE_RANGE_3`。`main` 以
`eeprom_store(12345U)` 证明写入，再读回打印
`after_store_seq` 与 `after_store_value`。`print_u32`
固定输出 10 位零填充加换行。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `uart_init` 配 AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| FLASH | 存储区 | Sector 11，基址 `0x080E0000`，前 256 个字 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 记录是序号与值的一对字，word 1 至 254 最多容纳
  127 对完整记录，word 255 余下一个孤字。
- 序号始终取上次序号加 1，`eeprom_last_value` 在
  读到 `0xFFFFFFFFUL` 时停止；写满后擦除会让序号
  从 1 重新开始。
- 只写字不写半字或字节，`flash_word` 用
  `*(volatile uint32_t *)` 读回；`volatile` 阻止编译器
  把读回缓存到寄存器，看到的是刚写入的值。
- 擦除电压范围固定 `FLASH_VOLTAGE_RANGE_3`；`print_u32`
  固定 10 位零填充，四个输出共用同一格式。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，随后 `last_seq=` 与
`last_value=`，写入 12345 后 `after_store_seq=` 递增 1、
`after_store_value=12345`，最后 `flash-eeprom done`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 每次启动都从空存储开始 | 魔数被写坏，`eeprom_init` 每次擦除 | 保持 word 0 只写 `EEPROM_MAGIC` |
| 序号不递增 | `seq + 1U` 被改成固定值 | 恢复取上次序号再加 1 |
| 写入后读回旧值 | `flash_word` 的 `volatile` 读回被改 | 恢复 `*(volatile uint32_t *)` 读回 |
| 满了以后写入覆盖旧记录 | 写满时未擦除而直接写 word 1 | 恢复找空槽返回 `0U` 时擦除重写 |
| 数字不足 10 位 | `print_u32` 改成按位长输出 | 恢复固定 10 位零填充 |

构建 VERIFIED（Round 39）。
硬件行为 INCONCLUSIVE：未烧录、未验证追加日志的序号加 1 写入与魔数不符或写满时擦除重写的硬件行为、`FLASH_VOLTAGE_RANGE_3` 下字编程的硬件行为、以及 `store(12345)` 读回证明的硬件行为。

## 深度文档（Round 65）

### 原理

本页讲扫描的步进、容量边界与返回值处理。
`eeprom_last_value` 的循环体里有一次 `i++`，再
加上 `for` 的 `i++`，每次前进 2 个字：读 `seq`
在 `i`，读 `value` 在 `i + 1`，只在 `seq` 位置
读到 `0xFFFFFFFFUL` 时停下，`value` 位置不做
检查。`eeprom_find_next` 从 word 1 找第一个
`0xFFFFFFFFUL`，找不到返回 `0U`。

容量按实际扫描推导：127 对记录占用 word 1 至
254，下一次 `eeprom_find_next` 返回 word 255，
`eeprom_store` 把序号写到 word 255、值写到
word 256。word 256 在 `EEPROM_WORD_COUNT` 的
扫描窗口之外，但仍在 Sector 11（128 KiB）内部；
`eeprom_last_value` 前进到 word 255 时会读到
这对记录。再下一轮 `find_next` 扫不到空槽，
返回 `0U`，擦除扇区、重写魔数，从 word 1
重新写起。所以容量是 128 对记录，序号从 1
重新开始。`eeprom_store` 先找槽，满时擦除并
重写魔数，再用 `eeprom_last_value` 取上一条
序号，写 `seq + 1U` 与新值。

`HAL_FLASH_Program` 与 `HAL_FLASHEx_Erase` 的
返回值代码都不检查，`sector_error` 只作为
输出参数传入，不读取。`eeprom_init` 只检查
word 0 的魔数，日志区损坏时不做修复。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `uart_init` 配 AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| FLASH | 存储区 | Sector 11，基址 `0x080E0000`，扫描窗口前 256 个字 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- `EEPROM_WORD_COUNT` 为 `256U` 只界定扫描
  范围；第 128 对记录的值落在 word 256，
  改动该常量会改变容量推导。
- `eeprom_last_value` 只检查序号槽是否擦除；
  序号有效但值槽擦除时，`last_value` 读到
  `0xFFFFFFFFUL`。
- 编程与擦除的返回值未检查；写失败时串口
  仍会打印读回结果，读回值即为实际存储内容。
- `flash_word` 用 `*(volatile uint32_t *)` 读回，
  阻止编译器把读回缓存到寄存器。
- `print_u32` 固定输出 10 位零填充加换行。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，随后 `last_seq=` 与
`last_value=`，写入 12345 后 `after_store_seq=` 递增 1、
`after_store_value=12345`，最后 `flash-eeprom done`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 写满后序号从 1 重新开始 | 128 对记录写满后擦除重写 | 知晓擦除后序号归 1 的行为 |
| `last_value` 读到 `4294967295` | 序号有效但值槽仍为擦除态 | 检查该对记录是否完整写入 |
| 写失败后仍打印读回结果 | 编程返回值未检查 | 检查 `HAL_FLASH_Program` 的返回值 |
| 魔数完好但日志损坏时不修复 | `eeprom_init` 只检查 word 0 | 知晓初始化只校验魔数 |
| 数字不足 10 位 | `print_u32` 改成按位长输出 | 恢复固定 10 位零填充 |

构建 VERIFIED（Round 39）。
硬件行为 INCONCLUSIVE：未烧录、未验证扫描步进 2 与第 128 对记录落在 word 256 的硬件行为、编程与擦除返回值未检查时写失败的硬件行为、以及 `eeprom_init` 只校验魔数的硬件行为。

## 深度文档（Round 66）

### 原理

本页讲字寻址、魔数与首启/复位后的
预期状态。`flash_word(i)` 读
`EEPROM_BASE_ADDR + i * 4U` 的一个
32 位字，`EEPROM_BASE_ADDR` 为
`0x080E0000`，即 STM32F407 扇区 11
的起始地址。`EEPROM_MAGIC` 为
`0x45504552`，小端字节序下读作
`EEPR`。`eeprom_init` 只检查 word 0
是否等于魔数，不符时擦除整个扇区
再写魔数；擦除用 `FLASH_SECTOR_11`、
`NbSectors = 1`、`FLASH_VOLTAGE_RANGE_3`。
`print_u32` 输出九位零补数字加换行。

`eeprom_store` 先找第一个擦除态槽
（`0xFFFFFFFF`），满时擦除扇区并重写
魔数后从 word 1 重新写起；序号取
`eeprom_last_value` 的上一条序号加 1。
首启时 word 0 不符魔数，扇区被擦除，
`last_seq` 与 `last_value` 都是 0；
第一次存储写序号 1、值 12345 到
word 1 与 word 2。复位后 `last_seq`
读回 1、`last_value` 读回 12345，
第二次存储写序号 2。`HAL_FLASH_Program`
与 `HAL_FLASHEx_Erase` 的返回值代码
都不检查，`sector_error` 只作为输出
参数传入。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| 存储区 | Sector 11 | `0x080E0000` 起，实际使用前 256 个字（1024 字节） |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- `EEPROM_WORD_COUNT` 为 256，日志容量
  为 128 对（序号，值）；满后擦除
  扇区重启，序号从 1 重新开始。
- 擦除电压范围 `FLASH_VOLTAGE_RANGE_3`
  对应 2.7 至 3.6 V；供电低于该范围时
  擦除与编程都可能失败，而返回值未
  检查时故障静默。
- 每次存储只编程两个字，擦除只在
  首启或写满时发生；擦除次数决定
  扇区的磨损寿命。
- 链接脚本 `stm32f407.ld` 的 FLASH
  长度为 1 MiB，扇区 11 位于固件区
  之外；改动链接脚本时保持扇区 11
  不被程序占用。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，随后
`last_seq=` 与 `last_value=`（首启为
`000000000` 与 `000000000`，复位后为
上一轮存储的值），再打印
`after_store_seq=` 与
`after_store_value=`（值恒为 `000012345`），
最后 `flash-eeprom done`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `last_seq` 恒为 `000000000` | 扇区被擦除后魔数未写好或存储未落盘 | 检查 `HAL_FLASH_Program` 返回值与供电电压范围 |
| `after_store_seq` 不递增 | 日志扫描未读到上一条记录 | 确认 word 0 魔数与记录对齐，检查 `eeprom_last_value` 的步进 |
| 复位后 `last_value` 回到 0 | 扇区被重新擦除 | 确认魔数写入成功，检查 `eeprom_init` 的检查条件 |
| 串口无输出 | PA2 未接串口适配器 TX 或波特率不符 | 确认 115200 8N1 与共地，检查 `uart_init` 的 AF7 配置 |

构建 VERIFIED（Round 39）。
硬件行为 INCONCLUSIVE：未烧录、未验证魔数检查与扇区擦除在真实 Flash 上的行为、返回值未检查时写失败的硬件行为、以及首启与复位后 `last_seq` 递增的硬件行为。

## 深度文档（Round 67）

### 原理

本页讲扫描步进的对齐、
满仓边界与返回值未
检查的后果。`flash_word(i)`
读 `EEPROM_BASE_ADDR + i * 4U`
的一个 32 位字，地址用
`volatile` 解引用。
`eeprom_find_next` 从
word 1 扫描到 word 255，
返回第一个擦除态
`0xFFFFFFFF` 的下标，
全部占用时返回 0。
`eeprom_last_value` 从
word 1 起每次 `i++` 两
次：先读序号，遇到
擦除态即停，再读
`i + 1` 的值。记录
总是成对出现在奇数
下标，值在偶数下标；
第 128 对写在 word
255（序号）与 word
256（值），扫描范围
止于 255 仍能找到
该槽。`print_u32` 输出
9 位零补数字加换行，
共 10 字节。

`eeprom_store` 先取
`eeprom_last_value` 的
上一序号加 1，写
`slot` 与 `slot + 1`。
`slot == 0` 时擦除
扇区、重写魔数、从
word 1 重新写起，序号
从 1 重新开始。
`eeprom_init` 只检查
word 0 是否等于魔数
`0x45504552`（小端读
作 `EEPR`），不检查
其余记录。`flash_program_word`
每次编程都解锁、编程、
上锁；`HAL_FLASH_Program`
与 `HAL_FLASHEx_Erase`
的返回值都不检查，
`sector_error` 只作
输出参数传入。擦除用
`FLASH_SECTOR_11`、
`NbSectors = 1`、
`FLASH_VOLTAGE_RANGE_3`。
`EEPROM_WORD_COUNT`
为 256，窗口共 1024
字节，位于 128 KiB
扇区 11 的起始部分。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| 存储区 | Sector 11 | `0x080E0000` 起，实际使用前 256 个字（1024 字节） |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 容量为 128 对记录；
  满仓擦除后序号从 1
  重新开始，旧记录全部
  丢失。需要保留历史
  时改用环形或双扇区
  方案。
- 擦除电压范围 3 对应
  2.7 至 3.6 V；供电低
  于该范围时擦除与编程
  可能失败，返回值未
  检查时故障静默。
- 每次存储编程两个字，
  擦除只在首启或写满
  时发生；擦除次数决定
  扇区磨损寿命。
- 链接脚本 FLASH 长度
  为 1 MiB，扇区 11
  位于固件区之外；改
  链接脚本时保持扇区 11
  不被程序占用。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，
随后 `last_seq=` 与
`last_value=`（首启为
`000000000` 与
`000000000`，复位后
为上一轮存储的值），再
打印 `after_store_seq=`
与 `after_store_value=`
（值恒为 `000012345`），
最后 `flash-eeprom done`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `last_seq` 恒为 `000000000` | 扇区被擦除后魔数未写好或存储未落盘 | 检查 `HAL_FLASH_Program` 返回值与供电电压范围 |
| `after_store_seq` 不递增 | 日志扫描未读到上一条记录 | 确认 word 0 魔数与记录对齐，检查 `eeprom_last_value` 的步进 |
| 复位后 `last_value` 回到 0 | 扇区被重新擦除 | 确认魔数写入成功，检查 `eeprom_init` 的检查条件 |
| 写满后序号跳回 1 | 满仓擦除后从 word 1 重写 | 属预期行为；需要保留历史时改存储方案 |

构建 VERIFIED（Round 39）。
硬件行为 INCONCLUSIVE：未烧录、未验证满仓边界 word 255/256 的硬件行为、返回值未检查时写失败的硬件行为、以及扇区擦除后序号重置的硬件行为。
## 深度文档（Round 68）

### 原理

本页讲每次复位都
追加一条记录、编程
后不读回与魔数只
查首字。`main` 启动
顺序为 `eeprom_init`、
读 `eeprom_last_value`、
打印 `last_seq=` 与
`last_value=`、再
`eeprom_store(12345U)`、
重读并打印
`after_store_seq=` 与
`after_store_value=`。
每次复位都无条件
追加一条值 12345
的记录，所以首启
`last_seq` 为 0、存储
后为 1；第二启
`last_seq` 为 1、存储
后为 2。存储不是
幂等的，复位次数
即序号增长来源。

`flash_program_word`
只做解锁、编程、
上锁，不读回校验；
`HAL_FLASH_Program`
的返回值不检查。
`flash_erase_sector`
的 `sector_error` 只
作输出参数传入，不
检查、不打印。`eeprom_
init` 只检查 word 0
是否等于魔数
`0x45504552`，其余
记录不检查；魔数
匹配时即使记录区
损坏也直接使用。
`eeprom_store` 先调
`eeprom_last_value`
取上一序号，但把
返回值丢弃，只用
序号加 1 写新记录。
链接脚本 `stm32f407.ld`
的 `FLASH` 起始
`0x08000000`、长度
`0x00100000`，覆盖
到 `0x08100000`，
扇区 11（`0x080E0000`
起）位于声明长度
之内；扇区 11 是否
被程序占用取决于
实际镜像大小，不
是长度字段保证的。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| 存储区 | Sector 11 | `0x080E0000` 起，实际使用前 256 个字（1024 字节） |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 每次复位追加一条
  记录；128 次复位
  后写满，擦除后
  序号从 1 重新开始。
- 编程后不读回；
  需要确认落盘时
  在 `flash_program_word`
  后加读回比对。
- `eeprom_init` 只查
  魔数；记录区损坏
  时不会重建。
- 扇区 11 在链接
  长度之内；改固件
  时确认镜像未超过
  `0x080E0000`。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，
随后 `last_seq=` 与
`last_value=`（首启为
`000000000` 与
`000000000`，复位后
为上一轮存储的值），再
打印 `after_store_seq=`
与 `after_store_value=`
（值恒为 `000012345`），
最后 `flash-eeprom done`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 每次复位 `last_seq` 递增 | 每次复位无条件追加一条记录 | 以复位次数理解序号增长 |
| `after_store_value` 与写入不符 | 编程后不读回，失败静默 | 加读回比对并检查编程返回值 |
| 魔数匹配但记录读不出 | `eeprom_init` 只查 word 0 | 检查记录区并考虑重建逻辑 |
| 固件变大后存储区被占用 | 扇区 11 在链接长度之内 | 确认镜像未超过 `0x080E0000` |

构建 VERIFIED（Round 39）。
硬件行为 INCONCLUSIVE：未烧录、未验证每次复位追加记录的硬件行为、编程不读回时写失败的硬件行为、以及扇区 11 在链接长度之内的硬件行为。

## 深度文档（Round 69）

### 原理

本页讲存储的持久性与每次复位的读数。扇区 11（`0x080E0000`，128 KiB）的前 256 个字用作追加日志：word 0 存魔数 `0x45504552`（"EEPR"），从 word 1 起每两字存一条记录，依次是序号与值。未写入的字读作 `0xFFFFFFFF`，扫描到第一个擦除字即为下一个空位。`eeprom_store` 取上一条记录的序号加 1，与新值一起写入；存储区满时先擦除整个扇区、重写魔数，再从 word 1 重新开始。

每次复位都无条件追加一条值 `12345` 的记录，所以序号随复位次数增长：首启 `last_seq` 为 0、存储后为 1；第二启 `last_seq` 为 1、存储后为 2。存储不是幂等的，值恒为 12345，变化的只有序号。编程后不读回校验，`HAL_FLASH_Program` 与擦除的 `sector_error` 返回值不检查，魔数匹配时记录区不做完整性检查。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 存储 | 扇区 11 | `0x080E0000` 起，前 256 个字，Bank 1，电压范围 3 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

存储不需要外部器件，扇区 11 是否被程序占用取决于实际镜像大小，链接脚本的 1 MiB 长度字段只声明上限。八个实例中没有 `SystemClock_Config`，擦除与编程的时序由 HAL 处理。

### 关键参数与调优

- `EEPROM_WORD_COUNT` 为 256，记录从 word 1 开始、步进 2 字，共 128 对，最后一对占 word 255 与 256。改这个数时容量与擦除重来的阈值随之变化。
- 每个字单独解锁、编程、上锁；擦除只针对 `FLASH_SECTOR_11` 一个扇区，电压范围为 `FLASH_VOLTAGE_RANGE_3`。
- `print_u32` 固定输出 10 位零补数字加换行，`last_seq=`、`last_value=` 与 `after_store_*` 共用这一格式。
- 擦除只在魔数不匹配或存储区满时发生，正常复位只追加、不擦除。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，随后 `last_seq=` 与 `last_value=`（首启为 0 与 0，此后为上一启存下的序号与 12345），再打印 `after_store_seq=` 与 `after_store_value=`（12345），最后 `flash-eeprom done`。每启一次，`last_seq` 恰好比上一启的 `after_store_seq` 小 1。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 首启 `last_seq` 不为 0 | 扇区此前已写入过记录 | 擦除扇区后重新上电验证首启读数 |
| 每次复位序号都增长 | 每次复位都无条件追加一条记录 | 属预期行为；要幂等需改存储逻辑 |
| `after_store_value` 不是 12345 | 编程失败或记录区损坏，代码不读回校验 | 补读回校验后再判断写入是否成功 |
| 记录突然回到序号 1 | 存储区已满，触发整扇区擦除重来 | 以 128 对为容量上限规划写入次数 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 39）。
硬件行为 INCONCLUSIVE：未烧录、未验证追加日志在真实扇区 11 下的硬件行为、擦除重来时的硬件行为、以及无读回校验时写失败的硬件行为。

## 深度文档（Round 70）

### 原理

本页讲记录的实际跨度、两字编程的非原子性与扫描的终止条件。扇区 11（`0x080E0000`，128 KiB）的前段用作追加日志：word 0 存魔数 `0x45504552`（"EEPR"），从 word 1 起每两字存一条记录，依次是序号与值。128 对记录占 word 1 至 word 256，共 257 个字（含魔数）；`EEPROM_WORD_COUNT` 为 256，`eeprom_find_next` 的扫描条件是 `i < EEPROM_WORD_COUNT`，最大空位为 word 255，随后 `eeprom_store` 写入 word 255 与 word 256。word 256 超出命名窗口 256 字，但仍在 128 KiB 扇区之内。

每条记录分两次编程：先写序号，再写值，每次编程单独解锁、编程、上锁。`HAL_FLASH_Program` 与 `HAL_FLASHEx_Erase` 的返回值不检查，擦除的 `sector_error` 也不用；编程后不读回校验。`eeprom_last_value` 从 word 1 起步进 2 字扫描，遇到序号为 `0xFFFFFFFF` 的字即停止，返回最后一条完整记录的序号与值；序号已写而值未写时，扫描会把 `0xFFFFFFFF` 当作值读出。`flash_word` 用 `volatile` 指针直接读闪存字。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 存储 | 扇区 11 | `0x080E0000` 起，前 257 个字，Bank 1，电压范围 3 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

存储不需要外部器件，扇区 11 是否被程序占用取决于实际镜像大小，链接脚本的 1 MiB 长度字段只声明上限。八个实例中没有 `SystemClock_Config`，擦除与编程的时序由 HAL 处理。

### 关键参数与调优

- `EEPROM_WORD_COUNT` 为 256，但记录实际延伸到 word 256；改这个数时要同时核对 `eeprom_find_next` 的扫描上界与 `eeprom_last_value` 的读出上界，容量与擦除重来的阈值随之变化。
- 擦除只针对 `FLASH_SECTOR_11` 一个扇区，电压范围为 `FLASH_VOLTAGE_RANGE_3`，擦除只在魔数不匹配或存储区满时发生，正常复位只追加、不擦除。
- 存储区满时先擦除整扇区、重写魔数，再从 word 1 重新开始；此时 `eeprom_last_value` 在空日志上返回序号 0，下一条记录序号为 1。
- `print_u32` 固定输出 10 位零补数字加换行，`last_seq=`、`last_value=` 与 `after_store_*` 共用这一格式。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，随后 `last_seq=` 与 `last_value=`（首启为 0 与 0，此后为上一启存下的序号与 12345），再打印 `after_store_seq=` 与 `after_store_value=`（12345），最后 `flash-eeprom done`。每启一次，`last_seq` 恰好比上一启的 `after_store_seq` 小 1。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 首启 `last_seq` 不为 0 | 扇区此前已写入过记录 | 擦除扇区后重新上电验证首启读数 |
| 每次复位序号都增长 | 每次复位都无条件追加一条记录 | 属预期行为；要幂等需改存储逻辑 |
| `after_store_value` 不是 12345 | 编程失败或记录区损坏，代码不读回校验 | 补读回校验后再判断写入是否成功 |
| 记录突然回到序号 1 | 存储区已满，触发整扇区擦除重来 | 以 128 对为容量上限规划写入次数 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 39）。
硬件行为 INCONCLUSIVE：未烧录、未验证记录跨度到 word 256 的硬件行为、两字编程非原子性的硬件行为、以及无读回校验时写失败的硬件行为。

## 深度文档（Round 71）

### 原理

本页讲固定位宽打印、逐字解锁与字粒度编程。`print_u32` 恒发 10 位十进制加换行，所以 `last_seq=0000000000`、`last_value=0000012345`、`after_store_seq=0000000001` 都带前导零，字段宽度固定便于按列解析。`flash_program_word` 每写一个字就走一遍 `HAL_FLASH_Unlock`、`HAL_FLASH_Program`、`HAL_FLASH_Lock`，一条记录的序号字与值字是两次独立的解锁与上锁，不是同一事务。编程调用固定为 `HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, ...)`，字粒度写，不支持字节或半字编程；`flash_word` 用 `volatile` 指针每次直接读总线。存储区只用 Sector 11 的前 256 个字（1 KiB），整个扇区 128 KiB。`eeprom_init` 在第一行打印之前就校验魔数，首启擦除发生在 `flash-eeprom ready` 之前。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 存储 | Sector 11 | `0x080E0000`，128 KiB，`FLASH_BANK_1`，电压范围 3 |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 只使能 USART2 时钟，PA2/PA3 的 GPIO 配置在 `main.c` 的 `uart_init` 里。链接脚本 `stm32f407.ld` 把 FLASH 长度限制为 1 MiB，Sector 11 留给本例。

### 关键参数与调优

- 逐字解锁与上锁把一条记录拆成两次独立操作；要原子性需在一次解锁内连续编程两字并在上锁前读回校验。
- 字粒度编程决定记录最小单位是 4 字节；需要字节级存储时需自管字内打包。
- 固定 10 位打印与 `print_u16` 的 5 位不同，跨实例解析脚本需按实例区分字段宽度。
- 只用扇区前 1 KiB，擦除粒度仍是整个 128 KiB 扇区；扩容到更多字需先确认扇区内无固件代码。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，随后 `last_seq=0000000000`、`last_value=0000000000`（首启），再打印 `after_store_seq=0000000001`、`after_store_value=0000012345` 与 `flash-eeprom done`，进入 100 ms 空闲循环。复位后 `last_seq` 与 `last_value` 显示上一条记录。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 字段带 10 位前导零 | `print_u32` 固定 10 位 | 按 10 位字段解析，或改打印函数 |
| 序号字与值字之间断电 | 两次独立解锁与上锁，非原子 | 一次解锁内连续编程两字并读回校验 |
| 字节级写入无效果 | 仅支持 `FLASH_TYPEPROGRAM_WORD` | 按字打包数据再编程 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 71，`arm-none-eabi-size`：text 29312，data 44，bss 1100，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证逐字解锁与字粒度编程在真实 Flash 上的硬件行为。

## 深度文档（Round 72）

### 原理

本页讲序号由扫描推导与满区擦除。存储区没有持久的计数器变量：每次 `eeprom_store` 先调用 `eeprom_last_value(&seq)` 扫一遍记录取最后一条序号，再写 `seq + 1`；`eeprom_find_next` 独立地从 word 1 向上扫第一个 `0xFFFFFFFF` 空槽。两条扫描各自独立，写序号字与写值字是两次 `HAL_FLASH_Program`。记录按 `(序号, 值)` 成对存放：`eeprom_last_value` 从 word 1 开始，读一个序号字后 `i++` 再读值字，步长 2，所以第 k 条记录占 word `2k - 1` 与 `2k`。word 0 是魔数 `0x45504552`（"EEPR"），容量为 word 1 至 256 共 128 对记录，最后一条落在 word 255 与 256。`eeprom_find_next` 扫描上限是 `i < EEPROM_WORD_COUNT` 即 word 1 至 255，返回 0 表示满区；`eeprom_store` 随即擦除整个 Sector 11 并重写魔数，所有历史记录同时消失。存储只用扇区前 1024 字节，占 128 KiB 扇区的 0.78125%。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 存储 | Sector 11 | `0x080E0000`，128 KiB，`FLASH_BANK_1`，电压范围 3 |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 只使能 USART2 时钟，PA2/PA3 的 GPIO 配置在 `main.c` 的 `uart_init` 里。Sector 11 是 1 MiB Flash 的最后一个 128 KiB 扇区，链接脚本 `stm32f407.ld` 的 FLASH 长度为 1 MiB，固件镜像本身必须短到不伸进该扇区。`flash_word` 用 `volatile` 指针直接读总线，`flash_program_word` 每写一个字走一遍解锁、编程、上锁。

### 关键参数与调优

- 序号由扫描推导而非计数器保存：改动记录布局后序号会随扫描结果变化，先核对步长 2 的配对再改容量。
- 满区处理是整扇区擦除：128 条记录写满后全部历史丢失，没有轮转或磨损均衡，容量规划按 128 条为一轮。
- 扫描上限到 word 255：最后一条记录的值字落在 word 256，扩容时先确认扫描上限与容量宏的一致性。
- 扇区只用前 1 KiB：扩容到更多字时先确认固件镜像未占用扇区其余部分。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，随后 `last_seq=0000000000`、`last_value=0000000000`（首启），再打印 `after_store_seq=0000000001`、`after_store_value=0000012345` 与 `flash-eeprom done`，进入 100 ms 空闲循环。复位后 `last_seq` 与 `last_value` 显示上一条记录。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 写满 128 条后读数归零 | 满区整扇区擦除，全部历史记录丢失 | 按 128 条为一轮规划容量，或改用轮转写入 |
| 序号与写入顺序不符 | 序号由 `eeprom_last_value` 扫描推导 | 复核步长 2 的配对扫描，再核对序号字 |
| 固件烧录后存储区被覆盖 | 镜像伸进了 Sector 11 | 检查 `arm-none-eabi-size` 的 text 是否远小于扇区边界 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 72，`arm-none-eabi-size`：text 29312，data 44，bss 1100，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证扫描推导序号与满区擦除在真实 Flash 上的硬件行为。

## 深度文档（Round 73）

### 原理

本页讲 `slot` 与 `seq` 独立推导时的半条记录自愈。`eeprom_store` 先调 `eeprom_find_next` 找第一个读作 `0xFFFFFFFF` 的空槽，再调 `eeprom_last_value` 扫出最后一条完整记录的序号，两条扫描互不依赖，写序号字与写值字是两次独立的 `flash_program_word`。如果断电发生在序号字写完、值字未写之前，`last_value` 会把值字读作 `0xFFFFFFFF` 并把它当作值返回，`after_store_value` 会打印 `4294967295`；下一次 `eeprom_store` 的 `find_next` 仍会返回这个空槽，`last_value` 在遇到未写的序号字时提前终止，序号取自上一条完整记录，接着把序号字与值字都重写，孤儿值字被覆盖，存储自愈。如果断电发生在值字写完之前而序号字已写，`find_next` 返回下一个空槽，`last_value` 读到的最后一条记录序号正确但值是 `0xFFFFFFFF`。`flash_erase_sector` 把 `sector_error` 传给 `HAL_FLASHEx_Erase` 但从不检查返回值，擦除失败时代码仍照常写魔数与记录。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 存储 | Sector 11 | `0x080E0000`，128 KiB，`FLASH_BANK_1`，电压范围 3 |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 只使能 USART2 时钟，PA2/PA3 的 GPIO 配置在 `main.c` 的 `uart_init` 里。Sector 11 是 1 MiB Flash 的最后一个 128 KiB 扇区，链接脚本 `stm32f407.ld` 的 FLASH 长度为 1 MiB，固件镜像本身必须短到不伸进该扇区。`flash_word` 用 `volatile` 指针直接读总线，`flash_program_word` 每写一个字走一遍解锁、编程、上锁。

### 关键参数与调优

- `slot` 与 `seq` 各自扫描推导：半条记录时两条扫描的结论可能不一致，写前先确认上一条记录的两个字都已写完。
- 两个字分两次编程、非原子：断电窗口内会出现序号已写而值未写的状态，读回时按 `0xFFFFFFFF` 值字识别。
- `sector_error` 未检查：擦除失败时仍继续写魔数，生产实现需检查 `HAL_FLASHEx_Erase` 的返回值。
- 容量为 word 1 至 256 共 128 对记录：写满后整扇区擦除，所有历史记录同时消失。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，随后 `last_seq=0000000000`、`last_value=0000000000`（首启），再打印 `after_store_seq=0000000001`、`after_store_value=0000012345` 与 `flash-eeprom done`，进入 100 ms 空闲循环。复位后 `last_seq` 与 `last_value` 显示上一条记录。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `last_value` 打印 `4294967295` | 上一条记录只写了序号字，值字仍是擦除态 | 重新写入该槽的两个字，或等待下一次 `eeprom_store` 自愈覆盖 |
| 擦除后读数仍是旧值 | `sector_error` 未检查，擦除失败仍继续写 | 检查 `HAL_FLASHEx_Erase` 返回值与 `sector_error` |
| 写满 128 条后读数归零 | 满区整扇区擦除，全部历史记录丢失 | 按 128 条为一轮规划容量，或改用轮转写入 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 73，`arm-none-eabi-size`：text 29312，data 44，bss 1100，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `slot` 与 `seq` 独立推导的半条记录自愈在真实 Flash 上的硬件行为。

## 深度文档（Round 74）

### 原理

本页讲每字编程的解锁/上锁与窗口边界读。`flash_program_word` 每写一个字走一遍 `HAL_FLASH_Unlock`、`HAL_FLASH_Program`、`HAL_FLASH_Lock`，`HAL_FLASH_Program` 的返回值未检查，写后也不回读校验。`flash_word` 用 `volatile uint32_t` 指针直接读总线地址 `EEPROM_BASE_ADDR + index * 4U`。`eeprom_last_value` 的循环用体内 `i++` 加循环头 `i++` 实现步长 2，每次读序号字 `flash_word(i)` 再读值字 `flash_word(i + 1U)`；循环条件是 `i < EEPROM_WORD_COUNT`（256），最大 `i = 255` 时会读到 word 256——恰是第 128 对记录的值字，该地址仍在 Sector 11 的 128 KiB 内，但已超出 `EEPROM_WORD_COUNT` 声明的窗口。`eeprom_find_next` 只扫描 `i = 1` 至 `255`，全部非擦除态时返回 0 表示满区。`eeprom_init` 只检查 word 0 的魔数 `0x45504552`（`"EEPR"`），魔数正确时不擦除、不修复其余内容。`print_u32` 用 `char buf[11]` 恒发 10 位十进制加换行。`eeprom_store` 先由 `eeprom_last_value` 推出序号再写 `seq + 1U`，写序号字与写值字是两次独立编程。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | `GPIO_AF7_USART2`，推挽，高速，不上拉；本例只发送 |
| 存储 | Sector 11 | `0x080E0000`，128 KiB，`FLASH_BANK_1`，电压范围 3 |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 只使能 USART2 时钟，PA2/PA3 的 GPIO 配置在 `main.c` 的 `uart_init` 里。Sector 11 是 1 MiB Flash 的最后一个 128 KiB 扇区，链接脚本 `stm32f407.ld` 的 FLASH 长度为 1 MiB，固件镜像本身必须短到不伸进该扇区。`flash_erase_sector` 把 `sector_error` 传给 `HAL_FLASHEx_Erase` 但从不检查返回值。

### 关键参数与调优

- 每字单独解锁/编程/上锁：批量写时锁开销随字数线性增加，合并写需先确认编程粒度与擦除约束。
- 写后无回读校验：`HAL_FLASH_Program` 失败时序号与值字仍按已写入处理，下一次扫描会读到未写完的配对。
- word 256 是第 128 对的值字：扩容或改 `EEPROM_WORD_COUNT` 时先确认 `find_next` 的扫描上界与 `last_value` 的 `i + 1` 读法。
- 魔数正确即跳过初始化：擦除后残留的旧记录不会被清理，除非魔数本身被破坏。

### 预期输出与故障排查

预期输出：`flash-eeprom ready`，随后 `last_seq=0000000000`、`last_value=0000000000`（首启），再打印 `after_store_seq=0000000001`、`after_store_value=0000012345` 与 `flash-eeprom done`，进入 100 ms 空闲循环。复位后 `last_seq` 与 `last_value` 显示上一条记录。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 写后读回仍是 `0xFFFFFFFF` | `HAL_FLASH_Program` 失败而返回值未检查 | 检查编程返回值并回读校验 |
| 第 128 条记录读不到值 | `find_next` 只扫到 word 255，值字落在 word 256 | 按步长 2 的配对复核扫描上界与 `i + 1` 读法 |
| 魔数正确但内容错乱 | `eeprom_init` 只验魔数不修复其余内容 | 损坏时先擦除扇区再重写魔数 |
| 擦除后读数仍是旧值 | `sector_error` 未检查，擦除失败仍继续写 | 检查 `HAL_FLASHEx_Erase` 返回值与 `sector_error` |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 74，`arm-none-eabi-size`：text 29312，data 44，bss 1100，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证每字解锁/编程/上锁与 word 256 边界读在真实 Flash 上的硬件行为。

## 深度文档（Round 75）

### 原理

本页讲追加日志的记录格式与序号语义。存储区从 word 1 开始，每条记录占两个 word：先写序号 `seq + 1`，再写数据值。`eeprom_last_value` 从 word 1 逐对扫描，遇到 `0xFFFFFFFF`（擦除态）即停止，循环体内 `i++` 跳过数据 word，所以只读序号 word 与数据 word 的配对。`eeprom_find_next` 从 word 1 找第一个擦除态 word 作为下一条记录的位置，返回 0 表示存储已满。`eeprom_store` 满时先擦除整个 sector 11、重写 word 0 的魔数 `0x45504552`，再从 word 1 重新写入。`eeprom_init` 只在 word 0 不是魔数时才擦除并写魔数，正常启动不擦除。`EEPROM_WORD_COUNT` 为 256，word 0 占魔数，剩余 255 个 word 最多容纳 127 条配对记录；最后一条记录占用 word 254 与 255 时，`flash_word(256)` 的读越过 `EEPROM_WORD_COUNT` 范围。`print_u32` 固定输出 10 位零填充数字。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| 器件 | STM32F407 内部 Flash | sector 11，基址 `0x080E0000`，128 KiB，本例用前 256 个 word |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld` |
| 串口 | 调试输出 | 115200 8N1，无流控，`HAL_UART_Transmit` 阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟。`flash_erase_sector` 用 `FLASH_SECTOR_11`、`FLASH_BANK_1`、单 sector、`FLASH_VOLTAGE_RANGE_3`。链接脚本总 FLASH 为 1 MiB，sector 11 位于 `0x080E0000`，本例只用其前 1 KiB。

### 关键参数与调优

- 记录容量 127 条：`EEPROM_WORD_COUNT` 256 减去魔数 word 再除以 2，扩容时同步改 `EEPROM_WORD_COUNT` 与 `eeprom_find_next` 的扫描上限。
- 满时整体擦除：擦除后历史记录全部丢失，`seq` 从 1 重新开始，需要保留历史时改用环形结构。
- `seq` 单调递增：`eeprom_store` 先读最后序号再加 1，读回的 `last_seq` 与写入顺序一致。
- 魔数只在初始化时检查：sector 被外部擦除后重上电会重新初始化，运行中不重查魔数。

### 预期输出与故障排查

预期输出：先打印 `flash-eeprom ready`，再打印 `last_seq=` 与 `last_value=`（首次为空存储时为 0），随后写入 12345 后打印 `after_store_seq=` 与 `after_store_value=`，最后打印 `flash-eeprom done`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 每次上电 `last_seq` 都回到 1 | sector 被擦除或魔数未写入 | 检查 `eeprom_init` 的魔数分支与擦除结果 |
| 写入后读回值错位 | 记录配对扫描漏掉 `i++` | 按两 word 一条记录复核 `eeprom_last_value` |
| 存储写满后数据丢失 | 满时整体擦除的预期行为 | 按 127 条容量规划写入次数或改环形结构 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 75，`arm-none-eabi-size`：text 29312，data 44，bss 1100，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证追加日志记录格式与满存储擦除在真实 Flash 上的硬件行为。

## 深度文档（Round 76）

### 原理

本页讲 Flash 编程的解锁节奏与断电持久性。`flash_program_word` 每写一个 word 都单独走一遍解锁、编程、上锁，`HAL_FLASH_Program` 的返回值未检查；`flash_erase_sector` 用 `FLASH_VOLTAGE_RANGE_3`（2.7–3.6 V 供电范围）擦除整个 sector 11（128 KiB），`HAL_FLASHEx_Erase` 的返回值与 `sector_error` 都未检查。Flash 只能把位从 1 写成 0，未擦除的 word 无法重写：`eeprom_store` 依赖 `eeprom_find_next` 找到第一个擦除态 word（`0xFFFFFFFF`）才写入，满时才整体擦除。`eeprom_store` 先找空位、再读最后序号、然后写 `(seq + 1, value)` 两字；满时擦除并重写魔数后 `slot = 1`，此时读回的 `seq` 为 0，写入的序号从 1 重新开始。`flash_word` 用 `volatile uint32_t *` 直接读 `EEPROM_BASE_ADDR + index * 4`，地址天然 4 字节对齐。魔数 `0x45504552` 是字符串 "EEPR" 的字面值，只在 `eeprom_init` 时检查一次。`main` 只在上电时做一次 `eeprom_store(12345)`，所以持久性只能跨复位观察：首次上电 `last_seq` 与 `last_value` 为 0，写后为 1 与 12345；第二次上电 `last_seq` 读回 1、`last_value` 读回 12345，写后变为 2 与 12345。`print_u32` 固定输出 10 位零填充。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 / PA3 | USART2 TX / RX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| 器件 | STM32F407 内部 Flash | sector 11，基址 `0x080E0000`，128 KiB，本例用前 256 个 word（1 KiB） |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld`（FLASH 1 MiB / RAM 128 KiB，栈 0x400） |
| 串口 | 调试输出 | 115200 8N1，无流控，`HAL_UART_Transmit` 阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟。链接脚本总 FLASH 为 1 MiB，sector 11 位于 `0x080E0000`，本例只用其前 1 KiB。`CMakeLists.txt` 链接 `stm32f4xx_hal_flash.c`、`stm32f4xx_hal_flash_ex.c` 与 `stm32f4xx_hal_flash_ramfunc.c`。

### 关键参数与调优

- 每个 word 单独解锁/编程/上锁：两字一条记录意味着每次存储两次解锁循环，批量写入时可把解锁合并到整条记录，但必须保证编程期间不被中断打断。
- 擦除粒度是整个 sector：只用前 1 KiB，满时擦除仍要擦 128 KiB，擦除耗时与磨损都按整 sector 计算。
- 记录容量 127 条：`EEPROM_WORD_COUNT` 256 减去魔数 word 再除以 2，扩容时同步改 `EEPROM_WORD_COUNT` 与 `eeprom_find_next` 的扫描上限。
- 满时整体擦除：历史记录全部丢失，`seq` 从 1 重新开始，需要保留历史时改用环形结构。
- 供电范围 `FLASH_VOLTAGE_RANGE_3` 假设 2.7–3.6 V：低于 2.7 V 时擦除与编程可能失败，而返回值未检查会让失败静默。

### 预期输出与故障排查

预期输出：先打印 `flash-eeprom ready`，再打印 `last_seq=` 与 `last_value=`（首次为空存储时为 0），随后写入 12345 后打印 `after_store_seq=` 与 `after_store_value=`，最后打印 `flash-eeprom done`。复位后再烧录或直接复位，第二次上电的 `last_seq` 与 `last_value` 应显示上一次写入的结果。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 每次上电 `last_seq` 都回到 1 | sector 被擦除或魔数未写入 | 检查 `eeprom_init` 的魔数分支与擦除结果 |
| 写入后读回值错位 | 记录配对扫描漏掉 `i++` | 按两 word 一条记录复核 `eeprom_last_value` |
| 存储写满后数据丢失 | 满时整体擦除的预期行为 | 按 127 条容量规划写入次数或改环形结构 |
| 擦除后读数仍是旧值 | `sector_error` 未检查，擦除失败仍继续写 | 检查 `HAL_FLASHEx_Erase` 返回值与 `sector_error` |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 76，`arm-none-eabi-size`：text 29312，data 44，bss 1100，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证逐字解锁/编程/上锁与跨复位持久性在真实 Flash 上的硬件行为。
