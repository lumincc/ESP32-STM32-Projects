# ds18b20-it — STM32F407 DS18B20 multi-sensor 1-Wire ROM search

## 目的

Enumerate every DS18B20 on a shared 1-Wire bus with a ROM
search, then read each sensor individually (MATCH ROM) on a
1-second TIM2 interrupt schedule. Distinct from `ds18b20`,
which uses Skip ROM and polls one sensor in a loop.

## 原理

PA0 is the single 1-Wire data line (push-pull with pull-up,
switched to input for sampling). `ow_reset()` issues the
500 µs reset pulse and samples the presence pulse;
`ow_write_bit`/`ow_read_bit` use 10/60 µs and 10/20/50 µs
slots, with delays from a busy-wait loop (42 cycles per
microsecond at 84 MHz). `ow_search()` runs the standard
Dallas/Maxim ROM traversal (SEARCH ROM 0xF0, 64 bits,
`last_discrepancy` tracking) and collects up to 4 ROM codes.
TIM2 (prescaler 83, period 999999) fires a 1-second
interrupt that sets `poll_pending`; the main loop then
converts and reads each ROM individually with MATCH ROM
(0x55), CONVERT T (0x44) and READ SCRATCHPAD (0xBE),
converting the 1/16 °C raw value to 1/10 °C. Independent
rewrite; no reference implementation was copied.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| 1-Wire data | PA0 | Up to 4 DS18B20 sensors |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `ds18b20-it start`, one
`found rom=` line per sensor, `devices=NNNNN`, then
`ds18b20-it polling`. Every second it prints `dev=`,
`rom=` and `temp_x10=` for each discovered sensor. With no
sensor wired it prints `no device`.

## 构建

```sh
cmake -S examples/stm32f4/ds18b20-it -B build/ds18b20-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ds18b20-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with
one or more DS18B20 sensors on PA0 and check the `found rom=`
and `temp_x10=` lines on USART2 (PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 37). Hardware INCONCLUSIVE — DS18B20
availability was not confirmed and flashing/reading were
not run.

## 深度文档（Round 47）

### 原理

`ds18b20-it` 在 1-Wire 总线上枚举并轮询多只 DS18B20：上电后
先用 Dallas/Maxim ROM 搜索（`0xF0` SEARCH ROM，64 位逐位遍历，
`last_discrepancy` 记录下一次要翻转的分支）发现最多 4 只器件，
ROM 码存入 `rom_table`；随后 TIM2 每 1 s 置 `poll_pending`，
主循环对每只器件执行 MATCH ROM（`0x55`）+ CONVERT T（`0x44`），
延时 1 s 后再 MATCH ROM + READ SCRATCHPAD（`0xBE`）读温度，
按 `temp_x16 * 10 / 16` 换算为 0.1 °C 打印。1-Wire 位时序由
`ow_delay_us` 的忙等循环实现（84 MHz 下每循环约 2 个周期，
`cycles = us * 42`），写位 10 µs 拉低后释放，读位在 10 µs 后
切输入采样。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| 1-Wire DQ | PA0 | `GPIO_MODE_OUTPUT_PP` / 输入切换，`GPIO_PULLUP` |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | DS18B20 ×1–4 | 寄生电源不用，独立供电 |

定时器参数：`TIM2` 预分频 83、周期 999999（1 s），
`HAL_NVIC_SetPriority(TIM2_IRQn, 2U, 0U)`。

### 关键参数与调优

- 忙等延时精度：`ow_delay_us` 的 42 循环/µs 假设每循环 2 个
  周期，实际受优化与中断影响；位时序裕量（写位 60 µs、
  读位 50 µs）足够，但若编译器把循环优化掉，时序会崩。
  调试时用逻辑分析仪核对复位脉冲 500 µs 与采样窗口。
- ROM 搜索的静态状态 `last_discrepancy` / `last_family`：
  必须在一次枚举中保持，`main` 里 `while (device_count <
  OW_MAX_DEVICES && ow_search(rom))` 的循环依赖它；重新枚举
  前应先复位这两个静态变量，否则第二次搜索会跳过器件。
- CONVERT T 后固定延时 1000 ms：12 位分辨率转换需约
  750 ms；多器件时每只都等 1 s，4 只器件一轮约 4 s，
  实际轮询周期远大于 TIM2 的 1 s 触发间隔，`poll_pending`
  只起“到点就读”作用。
- 温度换算 `temp_x16 * 10 / 16` 用有符号整数除法：负温度
  向零截断，误差不超过 0.1 °C；打印时对负值单独加 `-` 前缀。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，每个器件打印一行 `found rom=...`，
随后 `devices=N` 与 `ds18b20-it polling`，每轮每只器件打印
`dev=` / `rom=` / `temp_x10=`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `devices=0` / `no device` | 复位无 presence 脉冲 | 检查 PA0 上拉与器件供电 |
| 只找到一只 | ROM 搜索静态状态残留 | 重新上电枚举，检查 `last_discrepancy` |
| 温度恒为 850（85.0 °C） | 转换未完成就读 | 增大 CONVERT T 后延时 |
| 温度跳变 | 位时序不准 | 核对 `ow_delay_us` 与逻辑分析仪波形 |
| 读数偶发缺失 | `ow_reset` 返回 0 | 检查总线空闲电平与上拉 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 DS18B20 验证。

## 深度文档（Round 48）

### 原理

本页深入 ROM 搜索算法：每轮 `ow_search` 从复位开始发送
`0xF0`，随后 64 次逐位读取两个比较位——第一个是“总线上有
器件的 bit 0”，第二个是“bit 1”。两者不同时方向唯一；
两者都为 0 时出现分歧，`last_discrepancy` 记录本次搜索
最后一次分歧的位置，下一轮在该位置翻转方向以遍历另一支；
两者都为 1 时总线上无器件，返回 0。`last_family` 保存
上一轮找到的家族码（ROM 第 8 位），当 `i < last_discrepancy`
或家族码非零时，方向取自上一轮已找到的 ROM 码而非默认 0，
保证单器件时第二轮立即发现无更多器件。`discrepancy_found`
为 0 时把 `last_discrepancy` 清零，表示本轮未遇到分歧，
下一轮从头开始并最终返回 0 结束枚举。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| 1-Wire DQ | PA0 | 输出/输入切换，`GPIO_PULLUP` |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | DS18B20 ×1–4 | 独立供电（非寄生） |

ROM 搜索参数：`OW_MAX_DEVICES = 4`，`rom_table[4][8]`；
定时器 `TIM2` 预分频 83、周期 999999（1 s）。

### 关键参数与调优

- `last_discrepancy` 的语义：它是“上一次搜索最后一次
  分歧的位序号”，不是“已找到器件数”。单器件时第一轮
  无分歧（`discrepancy_found = 0`），清零后第二轮
  `i < 0` 永不成立、方向取 0，64 位走完返回 1 却读到
  同一 ROM——本例靠 `while` 循环里 `device_count < 4`
  与重复 ROM 的隐含问题，实际枚举依赖 `ow_search`
  在无新器件时返回 0；调试多器件时应记录每轮
  `last_discrepancy` 变化确认遍历正确。
- 64 位遍历的位序：`rom[(i - 1) / 8]` 与 `((i - 1) % 8)`
  把位序号映射到字节/位偏移，低位在前，与 1-Wire
  的 LSB-first 传输一致；颠倒位序会得到错误 ROM。
- 复位失败的兜底：`ow_reset` 无 presence 脉冲时
  `ow_search` 直接返回 0 并清零 `last_discrepancy`，
  避免脏状态污染下一轮枚举。
- 枚举与轮询的分离：枚举只在上电时执行一次，`rom_table`
  之后只读；若器件中途接入或拔出，需要重新枚举，
  本例不做热插拔检测。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，每个器件一行 `found rom=...`，
`devices=N`，随后每轮 `dev=` / `rom=` / `temp_x10=`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 枚举提前结束 | `last_discrepancy` 状态残留 | 重新上电枚举，检查静态变量 |
| 重复 ROM | 方向选择逻辑错误 | 核对分歧分支的 `search_direction` |
| 找不到第二只 | `last_family` 未保存 | 确认 `last_family = rom[0]` |
| 复位后无器件 | presence 脉冲未检测 | 检查 PA0 上拉与供电 |
| 枚举死循环 | `ow_search` 恒返回 1 | 检查 `i < last_discrepancy` 分支 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 DS18B20 验证。

## 深度文档（Round 49）

### 原理

本页分析轮询调度与阻塞时序：TIM2 每 1 s 置 `poll_pending`，
主循环在 `HAL_Delay(10)` 的空转间隙检查该标志并逐只读取。
`read_device_temp` 的流程是 MATCH ROM + CONVERT T、延时
1000 ms、再 MATCH ROM + READ SCRATCHPAD——单只器件一轮
约 1 s，4 只器件约 4 s。`poll_pending` 只起“到点就读”
作用：若上一轮尚未读完，下一次中断只是再次置 1，不会
排队，实际轮询周期由器件数决定而非 TIM2 的 1 s。`poll_count`
递增但从不打印，是纯调试计数。`read_device_temp` 里两次
`ow_reset` 的返回值都做了检查，失败时直接返回——但
`ow_read_byte` 读到的温度未做 CRC 校验，抓拍区 CRC
（字节 8）被忽略。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| 1-Wire DQ | PA0 | 输出/输入切换，`GPIO_PULLUP` |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | DS18B20 ×1–4 | 独立供电（非寄生） |

定时器参数：`TIM2` 预分频 83、周期 999999（1 s），
`HAL_NVIC_SetPriority(TIM2_IRQn, 2U, 0U)`。

### 关键参数与调优

- `poll_pending` 的合并语义：中断置位、主循环清零，同一
  标志只表示“有待读请求”；若一轮读取耗时超过 1 s，
  中断的置位会被清零后重新置位，实际效果是“读完就再读”，
  无丢轮问题。改用计数器可区分“漏读”与“合并”。
- CONVERT T 的 1000 ms 延时：12 位分辨率转换需约
  750 ms，延时不足会读到上次的旧值（表现为温度恒为
  85.0 °C 或不变）；延时过长则轮询周期变长。
- 抓拍区 CRC 未校验：`ow_read_byte` 只读了低/高两个
  温度字节，未读分辨率、配置与 CRC（字节 2–8）。读数
  异常时无法区分“转换未完成”与“总线噪声”，应在
  读完温度后继续读 CRC 并校验。
- `ow_delay_us` 的忙等精度：`cycles = us * 42` 假设每
  循环约 2 个周期；中断嵌套会拉长延时，位时序裕量
  （写位 60 µs、读位 50 µs）足够，但高频中断场景
  应改用定时器计数。
- `poll_count` 未打印：调试时可把它加到输出里，确认
  TIM2 中断实际触发频率与轮询节奏是否一致。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，每个器件一行 `found rom=...`，
`devices=N`，随后每轮 `dev=` / `rom=` / `temp_x10=`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 温度恒为 850（85.0 °C） | 转换未完成就读 | 增大 CONVERT T 后延时 |
| 温度跳变 | 位时序不准或 CRC 未校验 | 读抓拍区 CRC 并校验 |
| 轮询周期远大于 1 s | 器件数 × 1 s 延时 | 按器件数评估实际周期 |
| 读数偶发缺失 | `ow_reset` 返回 0 | 检查 PA0 上拉与供电 |
| 中断计数异常 | TIM2 配置错误 | 核对预分频 83、周期 999999 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 DS18B20 验证。

## 深度文档（Round 50）

本页复盘枚举顺序与 `rom_table` 的生命周期：表只在
上电时建立一次，之后每轮轮询都按表内索引寻址。

### 原理

枚举只发生在 `main` 启动段：`device_count` 先清零，
`while ((device_count < OW_MAX_DEVICES) &&
ow_search(rom))` 每找到一只，就把 `rom` 的 8 字节
拷贝到 `rom_table[device_count]`，打印 `found rom=`
并把 `device_count` 加一。`rom_table` 声明为
`static uint8_t rom_table[OW_MAX_DEVICES][8]`，
`OW_MAX_DEVICES` 为 4。发现顺序由 `last_discrepancy`
与 `last_family` 决定，属于总线遍历顺序。

枚举结束后才启动 TIM2：预分频 83、周期 999999，
84 MHz 除以 84 得到 1 MHz 计数，周期即 1 秒。
`HAL_TIM_PeriodElapsedCallback` 每秒把 `poll_count`
加一并置 `poll_pending`；主循环清零 `poll_pending`
后按 `idx` 从 0 到 `device_count - 1` 依次调用
`read_device_temp(idx)`。该函数两次 `ow_reset` 后各
发一次 MATCH ROM（`0x55`）加 `rom_table[index]`
的 8 字节，中间执行 CONVERT T（`0x44`）并
`HAL_Delay(1000)`，最后发 READ SCRATCHPAD（`0xBE`）
读低、高两个温度字节。

`poll_count` 只被递增，从未被读取或打印，主循环
节奏只由 `poll_pending` 决定。轮询期间拔掉一只
器件时 `ow_reset` 返回 0，`read_device_temp` 直接
返回，该索引无输出；`device_count` 与 `rom_table`
不变，没有重新枚举。新插器件同样要等复位。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据线 | 输出推挽 / 输入切换，上拉 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，约 1 s |
| 器件 | DS18B20 | 最多 4 只，ROM 码存入 `rom_table` |

### 关键参数与调优

- 枚举上限硬编码为 `OW_MAX_DEVICES = 4`：第 5 只
  不报错也不打印。需要更多器件时要同时扩大
  `rom_table` 的行数。
- 每个索引转换延时 1 秒：`device_count` 为 N 时
  一轮至少耗时 N 秒；`poll_pending` 被合并时
  `poll_count` 仍会增加。拔插器件只能复位重新枚举。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，逐行 `found rom=`，
`devices=N`，`ds18b20-it polling`，随后每轮每只器件
一行 `dev=` / `rom=` / `temp_x10=`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 某只器件某轮无输出 | 轮询中拔掉或复位无应答 | 确认 `ow_reset` 返回 1，复位后重新枚举 |
| 新插器件不出现 | 枚举只在上电执行一次 | 复位 MCU 重新枚举 |
| 轮询节奏与计数不一致 | `poll_count` 只增不读 | 把 `poll_count` 加入输出核对 TIM2 触发 |
| 某索引温度与 ROM 不对应 | `rom_table` 拷贝错位 | 比对 `found rom=` 与轮询打印的 `rom=` |

硬件行为 INCONCLUSIVE：未烧录、未连接多只真实 DS18B20 验证枚举顺序与拔插行为。

## 深度文档（Round 51）

本页复盘供电方式与时间预算：独立供电而非寄生，单线靠内部上拉，转换等待留有余量，一轮轮询耗时随器件数增长。

### 原理

代码里没有任何寄生供电处理。`ow_gpio_init`、`ow_set_input`、
`ow_set_output` 只把 PA0 在输出推挽与输入之间切换，全部带
`GPIO_PULLUP`，空闲拉高。DS18B20 由外部独立供电，PA0 只
承担数据线；转换期间不切换强上拉，器件靠独立电源完成
内部转换。单线只靠 MCU 内部上拉维持高电平，代码里没有
外部上拉电阻配置：`ow_reset` 拉低 500 µs 后释放，等待 70 µs，
再切输入采样 60 µs，上升沿速度直接决定 presence 采样可靠性。

`ow_delay_us` 是忙等：`cycles = us * 42U` 后循环 `__NOP()`，
每轮约 2 个周期，84 MHz 下约 42 次循环对应 1 µs。写一位
80 µs，读一位 90 µs，复位约 630 µs。忙等期间 CPU 被占用，
TIM2 中断（优先级 2）仍可抢占并拉长延时，但不改变位序。

`read_device_temp` 不写分辨率配置（没有 `0x4E`），按默认
12 位分辨率工作，转换最长 750 ms，代码用 `HAL_Delay(1000)`
等待，留 250 ms 余量。单只器件一轮两次复位、两次 MATCH ROM
（`0x55` 加 8 字节 ROM）、一次 CONVERT T（`0x44`）、1000 ms
等待和一次 READ SCRATCHPAD（`0xBE`）加两字节读回，约 1.01 s。
N 只器件一轮约 N 秒，超过 TIM2 每 1 s 节拍，`poll_pending`
被合并，`poll_count` 只增不读。SKIP ROM（`0xCC`）可一次广播
转换并只等一次 750 ms，但读回仍要逐只 MATCH ROM；当前每只
独立 MATCH ROM 再转换，代价是每只多约 9 字节总线时间与
独立的 1000 ms 等待，收益是寻址无歧义，掉线时 `ow_reset`
返回 0 即跳过该索引。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据线 | 输出推挽 / 输入切换，`GPIO_PULLUP` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，约 1 s |
| 器件 | DS18B20 | 独立供电，最多 4 只 |

### 关键参数与调优

- 上拉只来自 MCU 内部上拉：长线、多器件时 presence 采样先出问题，
  板级需确认外部上拉是否已焊，代码本身不提供。
- 1000 ms 对 750 ms 转换留 250 ms 余量。缩短到 750 ms 以下时
  读回上一轮 scratchpad 值而非报错，温度滞后一轮。
- `ow_delay_us` 的 42 循环/µs 绑定 84 MHz。改系统时钟后
  80 µs 写槽与 90 µs 读槽按比例漂移。
- MATCH ROM 每只每阶段多发 9 字节；SKIP ROM 广播可省等待，
  但读回仍需 MATCH ROM，单只掉线时广播结果无从区分。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，逐行 `found rom=`，`devices=N`，`ds18b20-it polling`，随后每轮每只器件一行 `dev=` / `rom=` / `temp_x10=`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `ow_reset` 无 presence 应答 | 独立供电缺失或内部上拉不足 | 检查器件电源与 PA0 上拉，确认非寄生接法 |
| 温度读数为 850（85.0 °C） | 等待短于 750 ms，读到上电复位值 | 保持 `HAL_Delay(1000)`，不低于 750 ms |
| 轮询周期随器件数变长 | 每只器件独立等待约 1.01 s | 按 N 秒规划节拍，或改用 SKIP ROM 广播转换 |
| 某只器件温度滞后一轮 | 转换未完成就读 scratchpad | 检查 `HAL_Delay` 是否被中断抢占拉长或缩短 |
| 新插器件不出现 | 枚举只在上电执行一次 | 复位 MCU 重新枚举 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 DS18B20 验证独立供电、内部上拉与 750 ms 转换余量。

## 深度文档（Round 52）

### 原理

本页讲 scratchpad 格式与分辨率。`read_device_temp`
发 `0xBE`（READ SCRATCHPAD）后只读两个字节：
`low` 为字节 0 温度 LSB，`high` 为字节 1 温度 MSB，
拼成 `temp_x16 = (int16_t)((uint16_t)high << 8 | low)`，
单位为 1/16 °C，再换算 `temp_x10 = (temp_x16 * 10) / 16`
得到 1/10 °C 整数打印。整数除法向零截断，25.0625 °C
会打印为 250 而非四舍五入。

scratchpad 共 9 字节：字节 2 为 TH 上限告警阈值，
字节 3 为 TL 下限告警阈值，字节 4 为配置寄存器，
字节 8 为 CRC。只读前两字节温度成立，因为温度
固定在最前面；代价是丢掉全部诊断信息：TH / TL
告警无法判断，配置寄存器读不到，分辨率是否被改
过无法核实，CRC 不校验时线缆噪声造成的位翻转
会直接变成错误温度。`read_device_temp` 没有发
`0x4E`（WRITE SCRATCHPAD），配置寄存器保持上电
默认 12 位分辨率，温度步进为 1/16 °C，转换最长
750 ms，代码 `HAL_Delay(1000)` 覆盖。配置寄存器
高 2 位决定 9 / 10 / 11 / 12 位分辨率，位宽越低
转换越快、步进越大。

单器件总线可用 SKIP ROM（`0xCC`）跳过寻址，直接
对唯一器件发命令，省去每阶段 9 字节 ROM 码。本例
始终用 MATCH ROM（`0x55` 加 8 字节 ROM），因为
`ow_search` 已枚举 `rom_table`，多器件时 MATCH
保证只选中目标索引；SKIP ROM 转换可广播，但读
回 scratchpad 时多器件会同时驱动总线，无法分
辨归属。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据线 | 输出推挽 / 输入切换，`GPIO_PULLUP` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，约 1 s |
| 器件 | DS18B20 | 独立供电，最多 4 只 |

### 关键参数与调优

- 温度换算 `(temp_x16 * 10) / 16` 截断小数。需要
  精确 1/16 °C 时直接打印 `temp_x16`，不要先降精度。
- 只读 2 字节时 CRC 缺失。需要诊断时读满 9 字节，
  校验字节 8，并读字节 4 确认分辨率位。
- 默认 12 位分辨率转换最长 750 ms，`HAL_Delay(1000)`
  留 250 ms 余量。降到 9 位可把等待降到约 94 ms，
  但步进变为 0.5 °C。
- 单器件可用 SKIP ROM 省去 MATCH ROM 的 9 字节；
  多器件读回仍必须 MATCH ROM 逐只读取。

### 预期输出与故障排查

预期输出：逐行 `found rom=`，`devices=N`，随后每轮
每只器件一行 `dev=` / `rom=` / `temp_x10=`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 温度恒为 850（85.0 °C） | 转换未完成，读到上电复位值 `0x0550` | 保持 `HAL_Delay(1000)` 不低于 750 ms |
| 温度跳变且无告警信息 | 只读 2 字节，无 CRC 与 TH / TL | 读满 9 字节并校验 CRC |
| 温度步进粗于 0.0625 °C | 配置寄存器分辨率被改低 | 读字节 4 检查高 2 位分辨率位 |
| 单器件仍按 MATCH ROM 寻址 | 代码未使用 SKIP ROM | 单器件总线可改发 `0xCC` 简化流程 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 DS18B20 验证 scratchpad 9 字节布局、CRC 校验与分辨率配置行为。

## 深度文档（Round 53）

### 原理

本页讲 ROM 码结构与设备身份。每个 1-Wire 器件
的 ROM 码为 8 字节：字节 0 为 family code，
DS18B20 为 `0x28`；字节 1 到 6 为出厂序列号；
字节 7 为前 7 字节的 CRC8。`ow_search` 逐位
遍历 64 个 ROM 位，把结果拼进调用方传入的
`uint8_t rom[8]`，`main` 每次成功后把 8 字节
复制到 `rom_table[device_count]`，上限为
`OW_MAX_DEVICES` 4，`rom_table` 的类型是
`uint8_t [4][8]`。`read_device_temp` 用
MATCH ROM（`0x55`）加全部 8 字节 ROM 码选中
指定索引的器件，family 与序列号与 CRC 全部
原样重发。

`last_family` 是静态变量，记录上一轮成功搜索
得到的 `rom[0]`。下一轮搜索在两个读位相同时
做分支选择时，若 `i < last_discrepancy` 或
`last_family != 0U`，就重放上一轮 ROM 码的
对应位；只有 `last_family` 仍为 0 时才取 0
分支。这样每轮沿已走过的路径前进，只在新的
分歧点改道，搜索因此能逐个枚举所有器件。
family code 位于 ROM 最前面，搜索的终止条件
是某一位上两个读位同时为 1（总线上无器件），
`ow_search` 返回 0。代码从不检查 `rom[0]`
是否为 `0x28`，也不校验字节 7 的 CRC8，
`rom_table` 里存的任何 family 的器件都会被
当作 DS18B20 处理。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据线 | 输出推挽 / 输入切换，`GPIO_PULLUP` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，约 1 s |
| 器件 | DS18B20 | ROM 字节 0 为 `0x28`，最多 4 只 |

### 关键参数与调优

- `rom_table` 容量固定 4。超过 4 只器件时
  `while ((device_count < OW_MAX_DEVICES) && ...)`
  提前退出，剩余器件不出现在 `devices=` 计数中。
- MATCH ROM 必须发送完整 8 字节，含 CRC 字节。
  省略字节 7 会让器件拒绝匹配，读回时总线
  无应答。
- `last_family` 与 `last_discrepancy` 均为
  `ow_search` 内的静态变量，跨轮次保留。
  重新枚举前若器件集合已变化，应先复位
  这两个变量，否则分支重放基于旧路径。
- ROM 码不校验 family 与 CRC。混入非 `0x28`
  器件时，`0x44` / `0xBE` 命令的语义由该器件
  自行决定，温度换算失去依据。

### 预期输出与故障排查

预期输出：逐行 `found rom=`（8 字节十六进制），
`devices=N`，随后每轮每只器件一行 `dev=` /
`rom=` / `temp_x10=`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `devices=` 小于总线器件数 | `OW_MAX_DEVICES` 上限 4，或 `last_family` 路径重放错位 | 增大上限；检查 `last_discrepancy` 更新逻辑 |
| 出现非 `0x28` 的 ROM 码 | 总线混入其他 family 器件，代码不做 family 过滤 | 按 `rom[0]` 过滤，或分总线隔离 |
| 温度值与器件无关地异常 | CRC 字节未校验，ROM 码中途位翻转 | 读回 ROM 后校验字节 7 的 CRC8 |
| MATCH ROM 后无数据 | 只发送了部分 ROM 字节，器件未被选中 | 发送全部 8 字节 ROM 码 |

硬件行为 INCONCLUSIVE：未烧录、未连接多只真实器件验证 ROM 码 family 与 CRC 字节、mixed family 枚举与 `last_family` 分支重放行为。

## 深度文档（Round 54）

### 原理

本页讲 `ow_write_bit` 与 `ow_read_bit` 的时序
窗口。写 1 时先拉低 10 us，立即释放，再等
60 us，最后保持高电平 10 us 恢复，总槽宽约
80 us。写 0 时拉低 10 us 后不释放，继续等
60 us，低电平共 70 us，再释放并恢复 10 us。
读位先拉低 10 us，释放后等 20 us，再切输入，
再等 10 us 才采样，随后切回输出并恢复 50 us，
总槽宽约 90 us。采样点因此落在释放后约
30 us 处，器件在该时刻把读位电平放到总线上，
主机在输入模式下读 `HAL_GPIO_ReadPin`。

`ow_reset` 拉低 500 us，释放后等 70 us，切输入
再等 60 us 采样。采样点约在释放后 130 us，
落在 presence 脉冲的窗口内：读到低电平记为
`presence` 为 1，读到高电平记为 0。`ow_delay_us`
以 `cycles = us * 42U` 循环 `__NOP`，注释说明
每次循环约 2 个周期，84 MHz 下 84 个周期约
1 us。但 `ow_set_input` 与 `ow_set_output` 内的
`HAL_GPIO_Init` 耗时未计入延时，实际窗口比
名义值更长，读位的输入切换与采样间隔尤其
受此影响。

与 Dallas 规范对照：复位低电平至少 480 us，
500 us 满足要求；写 0 低电平至少 60 us，
70 us 满足要求；写 1 的低电平上限约为 15 us，
10 us 满足要求。槽宽至少 60 us，代码的 80 us
与 90 us 都留有余量，恢复时间 10 us 与 50 us
也高于规范的 1 us 下限。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据线 | 输出推挽 / 输入切换，`GPIO_PULLUP` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，约 1 s |
| 器件 | DS18B20 | 1-Wire 总线，`ow_delay_us` 42 周期 / us |

### 关键参数与调优

- `ow_delay_us` 的 42 依赖 84 MHz 主频与每循环
  约 2 个周期。若系统时钟改变，系数须按
  `主频 / (2 * 10^6)` 重算，否则所有槽宽同比漂移。
- 读位采样前的 `HAL_GPIO_Init` 开销不可忽略。
  时序紧张时应先把引脚切为输入再进入读槽，
  或把 20 us 与 10 us 两段延时合并为固定值。
- presence 采样点约在释放后 130 us。响应较慢
  的器件若在采样后才拉低总线，`ow_reset` 会
  误判无器件；延长 60 us 段前先确认器件响应上限。
- 写位与读位槽宽不同（80 us 与 90 us）。统一
  槽宽前先确认写 0 的 70 us 低电平不被压缩。

### 预期输出与故障排查

预期输出：逐行 `found rom=`，`devices=N`，随后
每轮每只器件一行 `dev=` / `rom=` / `temp_x10=`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `ow_reset` 恒返回 0 | presence 采样过早或过晚，器件脉冲未被捕获 | 核对释放后 70 us 与 60 us 两段延时及输入切换开销 |
| 写位被读成反值 | 写 1 的低电平超过上限，或写 0 的低电平不足 60 us | 保持写 1 拉低 10 us、写 0 拉低 70 us |
| 读位恒为 1 | 采样在释放后 30 us 之前，器件尚未拉低总线 | 保留 20 us 等待加 10 us 采样间隔 |
| 时钟换算后全线读错 | `ow_delay_us` 系数 42 与新主频不匹配 | 按新主频重算每微秒循环次数 |

硬件行为 INCONCLUSIVE：未烧录、未用逻辑分析仪验证写位 80 us 与读位 90 us 槽宽、presence 采样点与 `HAL_GPIO_Init` 开销的硬件行为。

## 深度文档（Round 55）

### 原理

本页讲 `ow_set_input` 与 `ow_set_output`
的模式切换。`ow_gpio_init` 把 PA0 配为
`GPIO_MODE_OUTPUT_PP`、`GPIO_PULLUP`、
`GPIO_SPEED_FREQ_HIGH`，并立即
`HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0,
GPIO_PIN_SET)`，总线从上电起就保持高
电平空闲。`ow_set_output` 写回输出推挽、
上拉与高速后补一次 `SET`；`ow_set_input`
把 PA0 改为 `GPIO_MODE_INPUT` 并保留
`GPIO_PULLUP` 与高速档位，输入模式下
没有输出电平可写，函数因此不调用
`WritePin`。

切换只发生在需要读总线的时刻。`ow_read_bit`
拉低再释放，等待 20 us 后调 `ow_set_input`，
再等 10 us 用 `HAL_GPIO_ReadPin` 采样，
随后立刻 `ow_set_output` 恢复驱动。
`ow_reset` 拉低 500 us、释放后等 70 us，
调 `ow_set_input` 再等 60 us 采样 presence，
最后 `ow_set_output`。`ow_write_bit` 全程
停在输出模式：拉低 10 us，按位决定是否
释放，最后无条件 `SET`。写位不切输入，
因为主机只驱动总线，不采样。

每次切换都是一次完整的 `HAL_GPIO_Init`。
读一个字节要 8 次读位，即 16 次
`HAL_GPIO_Init`。方案可行，是因为 1-Wire
槽宽以数十微秒计，初始化开销相对窗口
很小；代价是位速率被切换与
`ow_delay_us` 忙等主导，代码没有用直接
写 `MODER` 的方式绕过 HAL。TIM2 以预
分频 83、周期 999999 产生约 1 s 轮询
节拍，`HAL_TIM_PeriodElapsedCallback`
置 `poll_pending`。上拉是输入模式成立
的前提：主机释放总线后，高电平由
`GPIO_PULLUP` 维持，器件只在 presence
或读 0 时主动拉低。代码只设置内部上拉，
没有外部上拉电阻。若上拉缺失，输入采样
时总线悬空，presence 可能被判为无器件，
读位也可能采到漂移电平。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据线 | 输出推挽与输入切换，`GPIO_PULLUP`，高速，初始置高 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，约 1 s |
| 器件 | DS18B20 | 读位与复位时切输入采样，写位全程输出驱动 |

### 关键参数与调优

- 两个模式切换函数都保留 `GPIO_PULLUP`。
  输入模式的上拉决定释放后的高电平，
  输出模式的上拉为切回输入时的过渡
  提供兜底，两处都不要删。
- `ow_set_output` 的 `SET` 不可省略。
  每次切回输出后必须把总线拉回高电平，
  否则总线停在低电平，下一个槽位的
  起始条件被破坏。
- 读位采样必须落在 `ow_set_input` 之后，
  把采样移到切换之前会读到输出驱动的
  电平，读位恒为 1。提高位速率前先评
  估 `HAL_GPIO_Init` 的开销，直接寄存器
  切换须保持模式、上下拉与速度一致。

### 预期输出与故障排查

预期输出：逐行 `found rom=`，`devices=N`，
随后每轮每只器件一行 `dev=` / `rom=` /
`temp_x10=`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `ow_reset` 恒返回 0 | 输入模式无上拉，总线悬空采不到 presence 低电平 | 恢复 `GPIO_PULLUP` 并确认采样在切输入之后 |
| 读位恒为 1 | 采样在 `ow_set_input` 之前，读到输出驱动的高电平 | 保持切换后再采样 |
| 读位后总线停在低电平 | `ow_set_output` 漏掉 `SET`，切回输出后未恢复高电平 | 在切回输出后补 `WritePin` 置高 |
| 写位正常、读位全错 | 读位未切输入，主机持续驱动总线 | 在读位中补 `ow_set_input` 与 `ow_set_output` 一对切换 |

硬件行为 INCONCLUSIVE：未烧录、未验证每读位两次 `HAL_GPIO_Init` 模式切换、内部上拉单独维持总线高电平与 `ow_reset` 切输入采样 presence 的硬件行为。

## 深度文档（Round 56）

### 原理

本页讲 `poll_pending` 的合并语义与
`poll_count` 的计数。TIM2 以预分频
83、周期 999999 产生 1 s 节拍，
`HAL_TIM_PeriodElapsedCallback` 在
`Instance == TIM2` 时执行
`poll_count++` 并把 `poll_pending`
置为 `1U`。主循环发现 `poll_pending`
为真时，先清 0，再对
`rom_table` 中的每只器件调用一次
`read_device_temp(idx)`。`poll_pending`
是单比特标志，多个节拍在一次扫描
期间到期只会把同一标志保持为 1，
到期次数不会累积成待办队列；
`poll_count` 则每次到期都自增，记录
节拍总数，但代码从不打印或读取它。

清零放在扫描之前是关键：扫描期间
新到期的节拍会重新把 `poll_pending`
置 1，下一轮主循环仍会执行一次。
若清零移到扫描之后，扫描期间到期的
节拍会被清掉，轮询会丢一拍。
单只器件的 `read_device_temp` 先发
`MATCH ROM`（`0x55`）加 8 字节 ROM，
再发 `CONVERT T`（`0x44`）并
`HAL_Delay(1000)`，随后读
`READ SCRATCHPAD`（`0xBE`）的前两
字节，换算为 `temp_x10` 后打印。
多只器件时，每只都要走一遍完整的
转换等待，单轮扫描耗时随
`device_count` 增长。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据线 | 输出推挽与输入切换，`GPIO_PULLUP`，高速，初始置高 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，约 1 s，优先级 2 |
| 标志 | `poll_pending` / `poll_count` | `volatile uint8_t` 合并标志 / `volatile uint32_t` 到期计数 |

### 关键参数与调优

- 保持清零在器件扫描之前。把清零
  移到循环之后会吞掉扫描期间到期的
  节拍，输出间隔会无故拉长一拍。
- `poll_count` 只写不读。需要观测
  实际节拍数时，在扫描开始处打印它，
  不要用打印行数反推节拍数，合并
  会让两者不等。
- 每只器件的转换等待固定为
  `HAL_Delay(1000)`。器件数增加时
  单轮耗时接近 `device_count` 秒，
  节拍合并随之加剧，`poll_pending`
  的合并语义就是为此设计的。
- `OW_MAX_DEVICES` 为 4，`rom_table`
  按发现顺序填入。扫描循环上限用
  `device_count`，不是 `OW_MAX_DEVICES`，
  未发现的槽位不会被读取。

### 预期输出与故障排查

预期输出：`found rom=` 行，`devices=N`，
`ds18b20-it polling`，随后每轮每只
器件一行 `dev=` / `rom=` / `temp_x10=`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 两轮打印间隔明显大于 1 s | 多只器件的转换等待使单轮耗时超过节拍，多个到期被合并为一次扫描 | 按 `device_count` 估算单轮耗时，间隔大于 1 s 属预期 |
| `poll_count` 增长但打印轮数不增 | 标志合并只保留一次待办，计数与扫描次数本就不同 | 用 `poll_count` 观测节拍，用打印轮数观测实际扫描 |
| 扫描期间到期的节拍被吞掉 | 清零移到了器件循环之后 | 把 `poll_pending = 0U` 放回循环之前 |
| 某只器件温度行缺失 | `read_device_temp` 在 `ow_reset` 失败时直接返回 | 核对该器件 ROM 与总线复位时序 |

硬件行为 INCONCLUSIVE：未烧录、未验证多个 TIM2 节拍在一次扫描期间到期时 `poll_pending` 合并为一次、清零先于扫描保留新节拍、以及 `poll_count` 增长但不打印的硬件行为。

## 深度文档（Round 58）

### 原理

本页讲 1-Wire 字节的位序与 ROM 表的复制。`ow_write_byte`循环`i` 从 `0U`到`7U`，每次发送
`ow_write_bit((uint8_t)((value >> i) & 1U))`，即先发最低有效位，后发最高有效位。`ow_read_byte`对称地组装：
`value` 先置`0U`，循环 `i` 从 `0U` 到`7U`，执行`value |= (uint8_t)(ow_read_bit() << i)`，先收到的位放回最低位。
写与读都按 LSB优先，字节内部的位序因此在总线上与内存中的数值定义一致。

单个位的时序由`ow_write_bit` 与`ow_read_bit` 控制。写位先把 PA0 拉低`10U`微秒，有位时再拉高，等待`60U`
微秒后恢复高电平并等待 `10U`微秒。读位先拉低 `10U` 微秒，拉高后等待`20U`微秒，切到输入再等`10U`微秒采样，
随后切回输出等待 `50U`微秒。`ow_delay_us`按 `us * 42U`次空循环延时，注释假设84 MHz下每次循环约2 个周期。

ROM 发现结果先落在`main` 内的局部`uint8_t rom[8]`，由`ow_search` 按LSB优先逐位写入：
`rom[(i - 1U) / 8U] |= search_direction << ((i - 1U) % 8U)`，`i` 从 `1U` 到 `64U`。发现一只后，复制循环
`for (i = 0U; i < 8U;i++)`把`rom[i]` 逐个写到`rom_table[device_count][i]`，再打印 `found rom=`，用
`print_hex_byte(rom[i])`逐字节输出，最后`device_count++`。打印用的是局部`rom`，复制目标是文件作用域的
`rom_table[OW_MAX_DEVICES][8]`，其中`OW_MAX_DEVICES`为 `4U`，上限检查是`device_count <OW_MAX_DEVICES`。
`print_hex_byte` 发两个大写十六进制字符加一个空格，共 3字节，因此`found rom=`行在最后一个字节后还有一个空格，
再接换行。

`read_device_temp` 用`MATCH ROM` 命令`0x55U` 定向单只器件，随后按 `i` 从`0U` 到`7U` 写出全部 8 个
`rom_table[index][i]`。转换前写一次，读`READ SCRATCHPAD``0xBEU` 前再写一次，两次都写完整 ROM。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据 | 输出推挽上拉与输入上拉切换，初始高电平 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | 预分频 `83U`，周期 `999999U`，中断模式 |

### 关键参数与调优

- 写与读的循环都从`i = 0U` 起步，位序由 `>> i` 与 `<< i`决定。改成从`7U`递减会把字节位序颠倒，ROM
  与命令都会错位。
- 复制循环的 8 次迭代与 `rom` 的 8个字节一一对应，少一次会让`rom_table`残留上一只器件的字节。
- `print_hex_byte`的第三个字节是空格 ` `，不是换行。每行结束的换行由`uart_write("\n")`单独发出。
- TIM2 预分频 `83U`与周期 `999999U`配合 84 MHz 时钟注释为1 MHz 计数、1秒节拍，`HAL_TIM_Base_Start_IT`启动中断
  。
- `OW_MAX_DEVICES`为4，`device_count`只在复制与打印后自增，发现上限由循环条件控制。

### 预期输出与故障排查

预期输出：每只器件一行 `found rom=` 加8个空格分隔的十六进制字节，随后`devices=N` 与`ds18b20-it polling`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 读到的 ROM 字节位序颠倒 | `ow_read_byte` 的移位方向与 `ow_write_byte` 不一致 | 保持先收到的位放回 `<< i` 的低位 |
| `found rom=` 与后续 `rom=` 不一致 | 复制循环漏掉某个 `i`，`rom_table` 残留旧字节 | 核对 8 次复制与 `device_count` 自增顺序 |
| `found rom=` 行尾多一个空格 | `print_hex_byte` 的第三个字节是空格 | 属于格式定义，换行由 `uart_write` 发出 |
| `MATCH ROM` 后无响应 | 只写了部分 ROM 字节，器件未被选中 | 按 `i = 0` 至 `7` 写出全部 8 个 ROM 字节 |
| 器件数超过 4 只未全部出现 | `OW_MAX_DEVICES` 为 4，循环上限已到 | 扩大 `rom_table` 维度与上限常量 |

硬件行为 INCONCLUSIVE：未烧录、未验证 `ow_write_byte` 与 `ow_read_byte`的LSB优先位序在真实总线上的收发、8 字节
`rom` 复制到`rom_table[device_count]` 的完整性、以及 `MATCH ROM`写出全部 8 个 ROM字节后单只器件响应的硬件行为。

## 深度文档（Round 60）

### 原理

本页讲温度换算与转换等待。`read_device_temp` 先 `ow_reset()`，写
`MATCH ROM` 命令 `0x55U`，按 `i = 0U` 至 `7U` 写出该器件的全部 8 个 ROM
字节，再写 `CONVERT T` 命令 `0x44U`，然后 `HAL_Delay(1000)` 等待转换。
转换后重新复位、再次 `MATCH ROM` 写完整 ROM，写 `READ SCRATCHPAD`
命令 `0xBEU`，依次读两个字节：先读低字节 `low`，再读高字节 `high`。
两次 `ow_reset()` 失败时函数直接 `return`，不打印任何行。

换算把两个字节拼成有符号的 16 倍温度：
`temp_x16 = (int16_t)((uint16_t)high << 8 | low)`，再换算为 10 倍温度
`temp_x10 = (int16_t)((temp_x16 * 10) / 16)`。除法是 C 整数除法，
负数向零截断，`temp_x10` 的小数部分直接丢弃。打印时 `dev=` 与 `rom=`
各占一行，`temp_x10=` 后若为负先发 `-`，再用 `print_u16((uint16_t)(-temp_x10))`
打印 5 位零填充数字。`print_u16` 按 `10000U` 至 `1U` 逐位写出，末尾加换行。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据 | 输出推挽上拉与输入上拉切换，初始高电平 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | 预分频 `83U`，周期 `999999U`，中断模式，优先级 2 |
| 器件 | DS18B20 | 最多 `OW_MAX_DEVICES` 4 只，ROM 表 `rom_table[4][8]` |

### 关键参数与调优

- 转换等待固定为 `HAL_Delay(1000)`。12 位分辨率转换需要 750 ms，
  1000 ms 留有余量；缩短等待会读到上次转换的旧 scratchpad。
- `ow_delay_us` 按 `us * 42U` 次 `__NOP` 循环延时，注释假设 84 MHz 下
  每次循环约 2 个周期；时钟变化时写位与读位的微秒时序随之漂移。
- `temp_x10` 的整数除法向零截断，`temp_x16` 为 `-25` 时 `-250 / 16`
  截断为 `-15` 而非 `-16`，这是舍入方式而非传感器误差。
- `read_device_temp` 的两次复位任一失败都静默返回，`poll_pending` 仍会被
  主循环清零，下一秒才重试。`HAL_Delay(1000)` 在每只器件轮询里串行执行，
  器件越多一轮越长。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，每只器件一行 `found rom=` 加 8 个十六进制字节，
随后 `devices=N` 与 `ds18b20-it polling`；每秒每只器件打印 `dev=`、`rom=`、
`temp_x10=` 三行。无器件时打印 `no device`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 某只器件整轮无输出 | 两次 `ow_reset()` 任一失败，函数静默返回 | 检查总线与上拉，下一秒重试 |
| 温度值与上次相同 | `HAL_Delay(1000)` 被缩短，转换未完成 | 恢复 1000 ms 等待再读 scratchpad |
| 负温度少一位 | `temp_x10` 整数除法向零截断 | 属于舍入定义，确认公式 `(temp_x16 * 10) / 16` |
| `temp_x10=` 后数字少于 5 位 | `print_u16` 的零填充被改成按数值长度输出 | 恢复按 `10000U` 至 `1U` 逐位写出 |
| 器件数超过 4 只未全部出现 | `OW_MAX_DEVICES` 为 4，循环上限已到 | 扩大 `rom_table` 维度与上限常量 |

构建 VERIFIED（Round 37）。硬件行为 INCONCLUSIVE：未烧录、未验证
`CONVERT T` 后 `HAL_Delay(1000)` 等待与 `READ SCRATCHPAD` 的低高字节
顺序、`temp_x16` 拼成与 `temp_x10` 向零截断换算、以及复位失败时静默
返回的硬件行为。

## 深度文档（Round 61）

### 原理

本页讲启动枚举门控与 TIM2 晚启动。`main` 先 `HAL_Init()`、
`uart_init()`、`ow_gpio_init()`，打印 `ds18b20-it start` 后才开始
枚举：`while ((device_count < OW_MAX_DEVICES) && ow_search(rom))`
把每只器件的 ROM 复制进 `rom_table` 并打印 `found rom=`。
`devices=` 打印之后才判断 `device_count == 0U` 打印 `no device`，
然后才调 `tim_init()` 并打印 `ds18b20-it polling`。TIM2 的 1 秒
节拍只在枚举全部结束后才启动，枚举期间没有轮询。

无器件时主循环仍照常运行：`HAL_TIM_PeriodElapsedCallback` 每秒
置 `poll_pending`，主循环清零后对 `device_count` 为 0 的范围
不做任何读取，随后 `HAL_Delay(10)`。`uart_init` 在 `main.c` 里
先配 PA2 / PA3 再调 `HAL_UART_Init`；`HAL_UART_MspInit` 与
`HAL_TIM_Base_MspInit` 只使能对应外设时钟。`ow_delay_us` 按
`us * 42U` 次 `__NOP` 延时，注释假设 84 MHz 下每次循环约
2 个周期；代码没有 `SystemClock_Config`，实际时钟与假设不符时
写位与读位的微秒时序会一起漂移。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据 | `ow_gpio_init` 配输出推挽上拉，初始高电平；读时切输入上拉 |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | `tim_init` 配预分频 `83U`、周期 `999999U`，中断优先级 2 |
| 器件 | DS18B20 | 最多 `OW_MAX_DEVICES` 4 只，ROM 表 `rom_table[4][8]` |

### 关键参数与调优

- 枚举上限 `OW_MAX_DEVICES` 为 4。`ow_search` 返回 0 时循环
  结束，`device_count` 保持已找到的数量。
- `tim_init` 在枚举之后启动。把 `tim_init` 前移到枚举之前会
  让 `poll_pending` 在 `rom_table` 未填好时就被置位。
- `ow_delay_us` 的 `us * 42U` 假设 84 MHz。改时钟后要按
  实际周期重新换算系数，否则 500 us 复位脉冲与 60 us 读槽漂移。
- `tim_init` 用 `HAL_TIM_Base_Start_IT` 启动，`HAL_TIM_PeriodElapsedCallback`
  只在 `Instance == TIM2` 时置 `poll_pending` 与 `poll_count++`。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，每只器件一行 `found rom=` 加 8 个
十六进制字节，随后 `devices=N` 与 `ds18b20-it polling`；每秒每只
器件打印 `dev=`、`rom=`、`temp_x10=` 三行。无器件时打印 `no device`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 枚举未结束就开始轮询 | `tim_init` 被移到枚举循环之前 | 保持 `tim_init` 在 `devices=` 打印之后 |
| 无器件时每秒仍有节拍但无温度行 | `device_count` 为 0，主循环遍历空范围 | 属于预期，检查总线与上拉 |
| 器件出现后读不到温度 | `poll_pending` 在枚举前被置位并被清零 | 保持 TIM2 晚启动，枚举后重新武装 |
| 位时序漂移导致搜索失败 | `ow_delay_us` 的 84 MHz 假设与实际时钟不符 | 按实际时钟重新换算 `us * 42U` 系数 |
| 超过 4 只器件未全部出现 | `OW_MAX_DEVICES` 上限已到 | 扩大 `rom_table` 维度与上限常量 |

构建 VERIFIED（Round 37）。硬件行为 INCONCLUSIVE：未烧录、未验证
枚举全部结束后才启动 TIM2 的硬件行为、无器件时主循环空转
的节拍、`ow_delay_us` 的 84 MHz 假设在默认时钟下的实际微秒
时序、以及 `found rom=` 枚举顺序的硬件行为。

## 深度文档（Round 62）

### 原理

本页讲位槽时序与低位优先的字节组装。写位 `ow_write_bit` 先拉低 PA0
延时 10 us，若写 1 则拉高，随后延时 60 us 再拉高并延时 10 us；
写 0 时拉低保持整个槽。读位 `ow_read_bit` 先拉低 10 us 再拉高，
延时 20 us 后切到输入并延时 10 us 采样，随后切回输出并延时 50 us
恢复。`ow_set_input` 与 `ow_set_output` 每次都重新初始化 PA0 的
GPIO 模式，读与写之间切换方向而上拉保持。字节层低位优先：
`ow_write_byte` 按 `i` 0 至 7 写 `(value >> i) & 1U`，`ow_read_byte`
按 `value |= ow_read_bit() << i` 组装，第一个读到的位是最低位。
`ow_search` 的 `last_discrepancy` 与 `last_family` 是函数内静态量，
在 `main` 的枚举循环各次调用间保留；`rom` 字节用 `|=` 累积
`search_direction << ((i - 1U) % 8U)`，依赖 `main` 在循环前把
`rom[8]` 清零一次。两个读位同为 1 表示总线空，`ow_search` 返回 0；
复位失败时清 `last_discrepancy` 后返回 0。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据 | `ow_gpio_init` 配输出推挽上拉，初始高电平；读时切输入上拉 |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | `tim_init` 配预分频 `83U`、周期 `999999U`，中断优先级 2 |
| 器件 | DS18B20 | 最多 `OW_MAX_DEVICES` 4 只，ROM 表 `rom_table[4][8]` |

### 关键参数与调优

- 写槽为 10 us 拉低、60 us 槽体、10 us 恢复；读槽为 10 us 拉低、
  20 us 释放、10 us 采样、50 us 恢复，采样点在释放后约 30 us。
- 复位脉冲 500 us，释放后延时 70 us 再切输入采样 60 us 后判定
  `presence`；`ow_delay_us` 按 `us * 42U` 次 `__NOP` 换算，假设 84 MHz。
- 搜索遍历 64 位，`rom` 用 `|=` 累积而非赋值，第二次搜索依赖
  `last_discrepancy` 决定分支；`rom[8]` 只在枚举循环前清零一次。
- `OW_MAX_DEVICES` 为 4，枚举循环在 `ow_search` 返回 0 或达到上限时结束。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，每只器件一行 `found rom=` 加 8 个
十六进制字节，随后 `devices=N` 与 `ds18b20-it polling`；每秒每只
器件打印 `dev=`、`rom=`、`temp_x10=` 三行。无器件时打印 `no device`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| ROM 字节位序颠倒 | 写或读改成高位优先 | 恢复 `i` 0 至 7 的低位优先顺序 |
| 读位恒为 1 或恒为 0 | 采样点延时被改动，输入切换时机错位 | 保持释放 20 us 后切输入再延时 10 us 采样 |
| 只找到第一只器件 | `last_discrepancy` 在每次搜索后被清零 | 保持函数内静态量跨调用保留 |
| 复位后无 presence 判定 | 释放后 70 us 与 60 us 延时被改动 | 保持释放、切输入、采样三段延时顺序 |

构建 VERIFIED（Round 37）。硬件行为 INCONCLUSIVE：未烧录、未验证
写槽与读槽的微秒时序在默认时钟下的实际宽度、低位优先字节组装
的硬件行为、以及 `last_discrepancy` 跨调用保留时的多器件枚举顺序。

## 深度文档（Round 63）

### 原理

本页讲 scratchpad 的读取范围与逐器件转换。`read_device_temp` 写
`READ SCRATCHPAD` 命令 `0xBEU` 后只调两次 `ow_read_byte`，依次取
温度低字节 `low` 与高字节 `high`，再拼成 `temp_x16`；scratchpad
后续字节（分辨率配置与 CRC）从不读取，也不做 CRC 校验。代码里
没有 `WRITE SCRATCHPAD`，分辨率从未被写入，转换时长由器件当前
分辨率决定，等待固定为 `HAL_Delay(1000)`。每次转换都先 `ow_reset()`，
再写 `MATCH ROM` 命令 `0x55U` 与该器件的全部 8 个 ROM 字节，最后
写 `CONVERT T` 命令 `0x44U`，没有用 `SKIP ROM` 广播；多只器件时
转换与等待逐只串行执行。`HAL_TIM_PeriodElapsedCallback` 每秒把
`poll_count++` 并置 `poll_pending`，但 `poll_count` 在主循环里从不
被读取或打印，只作节拍计数。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据 | `ow_gpio_init` 配输出推挽上拉，初始高电平；读时切输入上拉 |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| TIM2 | 轮询节拍 | `tim_init` 配预分频 `83U`、周期 `999999U`，中断优先级 2 |
| 器件 | DS18B20 | 最多 `OW_MAX_DEVICES` 4 只，ROM 表 `rom_table[4][8]` |

### 关键参数与调优

- `READ SCRATCHPAD` 后只读 2 字节，温度之外的内容不解析；
  需要确认分辨率时要另行读第三字节起的配置字节。
- 转换等待固定 `HAL_Delay(1000)`，每只器件一次；4 只器件一轮
  转换等待可达 4 秒，`poll_pending` 在等待期间仍可被再次置位。
- 转换用 `MATCH ROM` 逐只寻址而非 `SKIP ROM` 广播，`ow_reset()`
  失败时函数静默返回，不打印该器件的行。
- `poll_count` 只在回调里自增，主循环只看 `poll_pending`；
  节拍次数无任何输出。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，每只器件一行 `found rom=` 加 8 个
十六进制字节，随后 `devices=N` 与 `ds18b20-it polling`；每秒每只
器件打印 `dev=`、`rom=`、`temp_x10=` 三行。无器件时打印 `no device`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 温度恒为上次值 | 转换等待被缩短，scratchpad 仍是旧值 | 恢复每只器件 `HAL_Delay(1000)` 再读 |
| 某只器件整轮无行 | 该次 `ow_reset()` 失败，函数静默返回 | 检查总线与上拉，下一秒重试 |
| 轮询周期明显超过 1 秒 | 多只器件逐只转换与等待串行 | 保持逐只 `MATCH ROM` 转换，评估器件数上限 |
| 读数无 CRC 把关 | 只读 2 字节，后续字节不读不校验 | 需要校验时补读 scratchpad 余下字节 |

构建 VERIFIED（Round 37）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `READ SCRATCHPAD` 只读前 2 字节时分辨率与 CRC 字节未读的硬件行为、逐只 `MATCH ROM` 转换下多器件轮询时长的硬件行为、以及 `poll_count` 只自增不输出的硬件行为。

## 深度文档（Round 64）

### 原理

本页讲 1-Wire 时序预算、微秒延时换算与温度换算。
复位把 PA0 拉低 `500U` 微秒，释放后等 `70U` 微秒切为
输入，再等 `60U` 微秒采样存在脉冲。写一位先拉低
`10U` 微秒，写 1 时立即释放，固定等 `60U` 微秒再释放
并等 `10U` 微秒，整槽 `80U` 微秒。读一位拉低 `10U`
微秒后释放，等 `20U` 微秒切输入、再等 `10U` 微秒采样，
切回输出后等 `50U` 微秒，整槽 `90U` 微秒。

`ow_delay_us` 用 `us * 42U` 次 `__NOP` 忙等，代码注释
假设 84 MHz 下每次循环约 2 个周期，即约 42 次循环对应
1 微秒。温度先按 `temp_x16 = (int16_t)((uint16_t)high << 8 | low)`
拼成 1/16 摄氏度的有符号值，再换算
`temp_x10 = (int16_t)((temp_x16 * 10) / 16)`。乘 10 除 16
是整数除法，向零截断，负温度的绝对值比真实值偏小一截。
`print_u16` 用 `/ 10000U`、`/ 1000U`、`/ 100U`、`/ 10U`、
`% 10U` 固定输出 5 位零填充加换行，`devices=` 与 `dev=`、
负温度的绝对值都走同一函数。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据 | 输出推挽或输入，上拉，高速；默认高电平 |
| PA2 | USART2 TX | `uart_init` 配 AF7_USART2，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| TIM2 | 轮询节拍 | MSP 使能 TIM2 与 `GPIOA` 时钟 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 延时系数 `42U` 绑定 84 MHz 与每循环约 2 个周期的
  假设；改系统时钟后 `500U`、`70U`、`60U` 等槽宽都随之
  漂移，器件枚举与读数会先于其他功能失效。
- 写槽 `10 + 60 + 10` 微秒、读槽 `10 + 20 + 10 + 50`
  微秒；缩短前两段会让器件在采样窗口前就释放总线。
- `OW_MAX_DEVICES` 为 `4U`，`rom_table[4][8]` 与搜索
  循环上限一致，超过 4 只器件时多余器件不入表。
- `temp_x10` 的整数除法向零截断，`temp_x16` 为负时
  结果比向下取整大 1 个单位；显示分辨率是 0.1 摄氏度。
- `TIM2` 预分频 `83U`、周期 `999999U`，注释按
  84 MHz 除以 84 得 1 MHz 计数，周期即 1 秒；主循环
  用 `HAL_Delay(10)` 轮询 `poll_pending`。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，随后每只器件一行
`found rom=` 加 8 个十六进制字节，随后 `devices=N` 与
`ds18b20-it polling`；每秒每只器件打印 `dev=`、`rom=`、
`temp_x10=` 三行。无器件时打印 `no device`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 枚举不到器件 | `ow_delay_us` 的 42 与实际时钟不符 | 按实际时钟重算每微秒循环次数 |
| 存在脉冲采不到 | 复位后 `70U` 与 `60U` 等待被缩短 | 恢复复位槽的 500 / 70 / 60 微秒 |
| 负温度偏高 0.1 | 整数除法向零截断 | 保持 `(temp_x16 * 10) / 16`，知晓截断方向 |
| 数字不足 5 位 | `print_u16` 改成按位长输出 | 恢复固定 5 位零填充 |
| 轮询间隔不是 1 秒 | TIM2 预分频或周期被改 | 恢复预分频 `83U`、周期 `999999U` |

构建 VERIFIED（Round 37）。
硬件行为 INCONCLUSIVE：未烧录、未验证复位与读写槽时序在真实总线上的硬件行为、`ow_delay_us` 的 42 循环每微秒在默认时钟下的硬件行为、以及 `temp_x16` 向 `temp_x10` 整数截断换算的硬件行为。

## 深度文档（Round 65）

### 原理

本页讲 ROM 搜索的状态机、字节的位序与轮询节拍的
合并。`ow_search` 的 `last_discrepancy` 与
`last_family` 是静态变量，跨调用保留。每个位读
两次：`id_bit` 与 `cmp_id_bit`。两者都为 1 表示
总线无器件，返回 0；两者不同则取 `id_bit`；两者
相同且 `i < last_discrepancy` 或 `last_family != 0`
时取上一轮 `rom` 中的同位；否则取 0。写出的方向
与 `id_bit` 不同时记录 `last_discrepancy = i`；
整轮没有分歧时把 `last_discrepancy` 复位为 0，
`last_family` 取 `rom[0]`。`rom` 按位用 `|=` 累积，
`main` 在循环外只清零一次，后续轮次靠上一轮的
`rom` 决定分支。字节按 LSB 先行：写用 `value >> i`，
读用 `ow_read_bit() << i`。

`read_device_temp` 只读前两个字节拼 `temp_x16`，
不读分辨率与 CRC 字节。`CONVERT T` 后固定
`HAL_Delay(1000)`，每只器件约 1 秒；多只器件时
一轮轮询超过 1 秒。`poll_pending` 是标志而非计数：
TIM2 每秒置位一次，转换期间多次中断只合并成
下一次一轮。`poll_count` 在回调中自增，但代码
从不打印它。第二个 `ow_reset` 失败时
`read_device_temp` 静默返回，该器件本轮无输出。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据 | 输出推挽或输入，上拉，高速；默认高电平 |
| PA2 | USART2 TX | `uart_init` 配 AF7_USART2，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| TIM2 | 轮询节拍 | MSP 只使能 TIM2 与 `GPIOA` 时钟 |
| DMA / NVIC | 无 | TIM2 中断优先级 `(2U, 0U)`，在 `tim_init` 中设置 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |

### 关键参数与调优

- `last_discrepancy` 与 `last_family` 的静态性
  是搜索遍历的前提；改成局部变量会让每轮都
  从同一分支开始。
- `HAL_Delay(1000)` 是每只器件的固定转换等待，
  与器件数量无关；器件越多，一轮耗时越长。
- `OW_MAX_DEVICES` 为 `4U`，与 `rom_table[4][8]`
  和搜索循环上限一致。
- `print_hex_byte` 发两位十六进制加空格，行尾
  由 `uart_write("\n")` 补上。
- `temp_x10` 的负值用 `-temp_x10` 打印，代码
  只读前两字节，未做 CRC 校验。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，随后每只器件一行
`found rom=` 加 8 个十六进制字节，随后 `devices=N`
与 `ds18b20-it polling`；每秒每只器件打印 `dev=`、
`rom=`、`temp_x10=` 三行。无器件时打印 `no device`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 只找到第一只器件 | `last_discrepancy` 被复位或改成局部变量 | 保持静态变量与分歧记录逻辑 |
| 多只器件时轮询明显慢于 1 秒 | 每只器件固定等待 1000 毫秒 | 知晓节拍是标志合并，一轮耗时随器件数增长 |
| 某轮某只器件无温度行 | 第二次 `ow_reset` 失败后静默返回 | 检查总线连接与复位时序 |
| ROM 字节顺序颠倒 | 字节读写改成 MSB 先行 | 恢复 `>> i` 写、`<< i` 读的 LSB 先行 |
| 损坏的划痕区仍被接受 | 只读前两字节，无 CRC 校验 | 属于演示范围，需要时补读 CRC 字节 |

构建 VERIFIED（Round 37）。
硬件行为 INCONCLUSIVE：未烧录、未验证静态 `last_discrepancy` 与 `last_family` 遍历多只器件的硬件行为、`poll_pending` 标志合并下多器件轮询节拍的硬件行为、以及只读前两字节无 CRC 校验的硬件行为。

## 深度文档（Round 66）

### 原理

本页讲温度换算的截断、打印的定宽格式与
单总线读取的校验缺口。`read_device_temp`
对每只器件走 MATCH ROM（`0x55`）加 ROM
码，再发 CONVERT T（`0x44`），固定
`HAL_Delay(1000)` 等待转换，随后再次
MATCH ROM 并发 READ SCRATCHPAD（`0xBE`）。
只读前两个字节拼 `temp_x16`（1/16 °C
单位），不读分辨率与 CRC 字节。换算为
`temp_x10 = (temp_x16 * 10) / 16`，整数
除法向零截断，负温度的显示值比真实值
略高一分之内的误差；`int16_t` 范围内
乘 10 不溢出。

打印全部定宽：`print_u16` 输出五位零补
数字加换行，`dev=` 与 `devices=` 因此恒为
五位；`temp_x10` 负值先打印 `-` 再打印
绝对值。`ow_reset` 发 500 µs 复位脉冲，
70 µs 后切换输入采样 60 µs 判 presence。
位时序由 `ow_delay_us` 的忙等循环实现，
每微秒 42 次 `__NOP()`，注释假设 84 MHz；
本实例无 `SystemClock_Config`，实际时钟
为 `HAL_Init` 默认值，延时长度随时钟
变化。器件最多 `OW_MAX_DEVICES` 即 4
只，`device_count` 上限后不再搜索。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据 | 推挽输出加内部上拉，采样时切输入；上拉电阻由器件或外部提供 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| TIM2 | 1 秒节拍 | 预分频 83，周期 999999，NVIC 优先级 `(2U, 0U)` |
| 器件 | DS18B20 | 最多 4 只，共用 PA0 单总线，ROM 码 8 字节 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 转换等待固定 `HAL_Delay(1000)`，覆盖
  12 位分辨率约 750 ms 的转换时间；改动
  分辨率或器件数量时，单轮轮询时长约
  等于器件数乘以 1 秒。
- `ow_delay_us` 的 42 周期/微秒假设 84 MHz；
  换时钟配置时必须按实际主频重算该系数，
  否则复位与位时序全部漂移。
- `OW_MAX_DEVICES` 上限为 4，`rom_table`
  按此尺寸分配；增减器件数时同步改动
  上限与表大小。
- 温度只读前两字节且无 CRC 校验；需要
  可靠性时应读全 9 字节并校验 CRC8。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，每只器件一行
`found rom=` 加八个十六进制字节与空格，
随后 `devices=NNNNN`；有器件时打印
`ds18b20-it polling`，每秒对每只器件打印
`dev=NNNNN`、`rom=` 与 `temp_x10=NNNNN`
（负值带 `-`）。无器件时打印 `no device`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `devices=00000` 且 `no device` | PA0 无器件、presence 未检出或上拉缺失 | 确认器件接线与上拉，检查 `ow_reset` 的 presence 采样窗口 |
| `temp_x10` 恒为 `00850` | 读到上电缺省值或转换未完成 | 确认 `HAL_Delay(1000)` 覆盖转换时间，检查 MATCH ROM 后的命令序列 |
| 温度跳变或偶发缺行 | 无 CRC 校验，读取字节被干扰 | 读全 9 字节并校验 CRC8，必要时缩短总线 |
| 多只器件时轮询明显慢于 1 秒 | 每只器件约 1 秒转换等待，标志合并 | 以器件数乘 1 秒估算轮询周期，`poll_pending` 只合并不排队 |
| 器件数超过 4 只时少报 | `OW_MAX_DEVICES` 上限 | 增大上限并同步 `rom_table` 尺寸 |

构建 VERIFIED（Round 37）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `ow_delay_us` 的 42 周期假设在默认时钟下的实际延时、温度换算截断的串口显示、以及无 CRC 校验时错误字节的硬件行为。

## 深度文档（Round 67）

### 原理

本页讲位槽的微秒构成、
复位默认时钟下的时间
拉伸与搜索状态的持久性。
写一位的槽为 80 µs：
拉低 10 µs，写 `1` 时
立即释放、写 `0` 时再
保持 60 µs，最后释放
后等 10 µs。读一位的
槽为 90 µs：拉低 10 µs、
释放后等 20 µs、切输入
再等 10 µs 采样、切回
输出等 50 µs。复位脉冲
拉低 500 µs，释放后
等 70 µs、切输入等
60 µs 判 presence。

`ow_delay_us` 按
`us * 42U` 次 `__NOP`
延时，注释假设每循环
约 2 个周期、即 84 个
周期对应 1 µs。复位默认
状态主频为 HSI 16 MHz、
APB 分频为 1，按此换算
84 个周期实际为 5.25 µs，
所有名义微秒拉伸 5.25
倍：500 µs 复位实际约
2625 µs，80 µs 写槽
实际约 420 µs。TIM2
预分频 83 除以 APB1
定时器时钟，复位默认
16 MHz 时计数频率为
190.476 kHz，周期
999999 约为 5.25 秒，
不是注释的 1 秒。
器件能否容忍拉伸后的
槽宽未验证。

`ow_search` 用 `|=` 把
搜索方向逐位写入 `rom`
缓冲区，调用方必须传入
清零的数组；`main` 用
局部 `rom[8]` 清零后
传入。`last_discrepancy`
与 `last_family` 是静态
变量，跨调用保留，决定
下一次搜索在分歧位走
回哪一支。温度读取走
MATCH ROM（`0x55`）加
8 字节 ROM、CONVERT T
（`0x44`）、固定等待
1000 ms、再次 MATCH ROM、
READ SCRATCHPAD（`0xBE`），
只读前两字节拼
`temp_x16`，不读 CRC。
`temp_x10 = (temp_x16 * 10) / 16`
整数除法向零截断。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据 | 推挽输出加内部上拉，采样时切输入 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，NVIC 优先级 `(2U, 0U)` |
| 器件 | DS18B20 | 最多 4 只，共用 PA0 单总线，ROM 码 8 字节 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 延时系数 `42U` 与 TIM2
  预分频 `83U` 都绑定
  注释里的 84 MHz 假设；
  复位默认 16 MHz 下
  槽宽与节拍按 5.25 倍
  拉伸。改时钟后按实际
  主频重算两处。
- 转换等待固定 1000 ms，
  覆盖 12 位约 750 ms；
  器件数每增一只，单轮
  轮询约增 1 秒。
- `OW_MAX_DEVICES` 为 4，
  `rom_table` 按此分配；
  `poll_pending` 只合并
  不排队，`poll_count`
  只增不打印。
- 温度只读两字节且无
  CRC；可靠性要求时读
  全 9 字节并校验 CRC8。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，
每只器件一行 `found rom=`
加八个十六进制字节，随后
`devices=NNNNN` 与
`ds18b20-it polling`；每轮
对每只器件打印 `dev=`、
`rom=` 与 `temp_x10=NNNNN`
（负值带 `-`）。无器件
时打印 `no device`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 轮询周期约 5 秒而非 1 秒 | TIM2 预分频按 84 MHz 换算，APB1 为复位默认 16 MHz | 按实际 APB1 定时器时钟重算预分频 |
| 搜索偶发失败或 presence 误判 | 槽宽按 5.25 倍拉伸，采样窗口偏移 | 按实际主频重算 `ow_delay_us` 系数 |
| `temp_x10` 恒为 `00850` | 读到上电缺省值或转换未完成 | 确认 1000 ms 等待覆盖转换时间，检查命令序列 |
| 多只器件时轮询明显变慢 | 每只器件约 1 秒转换等待，标志合并 | 以器件数乘 1 秒估算轮询周期 |

构建 VERIFIED（Round 37）。
硬件行为 INCONCLUSIVE：未烧录、未验证复位默认时钟下 5.25 倍槽宽拉伸与 5.25 秒节拍的硬件行为、器件对拉伸槽宽的容忍度、以及无 CRC 校验时错误字节的硬件行为。
## 深度文档（Round 68）

### 原理

本页讲 ROM 缓冲的
复用、轮询标志的
合并与零器件时的
空转。`main` 声明
`uint8_t rom[8] = {0, ...}`
一次，放在 `while`
循环外；循环内每次
`ow_search(rom)` 成功
后把 8 字节拷入
`rom_table` 并计数，
但不重新清零 `rom`。
`ow_search` 用 `|=` 把
搜索方向逐位写入
`rom`，只置 1 不清 0；
第二只及以后器件的
搜索会在上一只的
残留位上叠加，`rom`
的非零位可能污染
后续结果。调用方需
在每次搜索前传入清
零数组，本例只在首
次前清零。

`poll_count` 在
`HAL_TIM_PeriodElapsedCallback`
中递增，但代码从不
读取或打印它，属写
只计数。`poll_pending`
由回调置位，主循环
清零后逐只读温；
中断在转换等待期间
到达时只合并为一次
待办，循环读完当前
轮后立即再读，不
排队、不丢轮次计数
（`poll_count` 除外）。
`device_count` 为 0 时
仍执行 `tim_init` 并
进入轮询循环，内层
`for` 零次执行，打印
`ds18b20-it polling` 后
空转。

`ow_reset` 释放后等
70 µs 再切输入，等
60 µs 采样 presence，
即释放后约 130 µs
判读。`print_u16` 固定
输出 5 位零补数字加
换行，共 6 字节，用于
`dev=`、`devices=` 与
温度幅值。温度幅值
界限：`temp_x16` 为
`int16_t`，`temp_x10 =
(temp_x16 * 10) / 16` 的
最小值为 -20480，
`print_u16((uint16_t)
(-temp_x10))` 不会
溢出 `uint16_t`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据 | 推挽输出加内部上拉，采样时切输入 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，NVIC 优先级 `(2U, 0U)` |
| 器件 | DS18B20 | 最多 4 只，共用 PA0 单总线，ROM 码 8 字节 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- `rom` 只在循环外
  清零一次；多器件
  搜索时每次搜索前
  重新清零 8 字节。
- `poll_count` 只增
  不读；需要轮次
  统计时在主循环
  打印它。
- `device_count` 为 0
  时轮询循环空转，
  无输出；先确认
  `found rom=` 出现
  再等温度行。
- 温度幅值上限 20480
  在 `uint16_t` 内；
  `print_u16` 的 5 位
  宽度覆盖全部温度
  幅值。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，
每只器件一行 `found rom=`
加八个十六进制字节，随后
`devices=NNNNN` 与
`ds18b20-it polling`；每轮
对每只器件打印 `dev=`、
`rom=` 与 `temp_x10=NNNNN`
（负值带 `-`）。无器件
时打印 `no device` 后
进入空转轮询。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 第二只器件 ROM 与首只相同或混杂 | `rom` 未在每次搜索前清零，`\|=` 叠加残留位 | 每次 `ow_search` 前清零 `rom[8]` |
| 轮询次数无从核对 | `poll_count` 只增不打印 | 在主循环打印 `poll_count` |
| 打印 `polling` 后无温度行 | `device_count` 为 0，内层循环零次执行 | 先确认 `found rom=`，再查总线与 presence |
| 温度幅值超 5 位 | 宽度与 `print_u16` 的 5 位定义不符 | 按 5 位零补格式读取 |

构建 VERIFIED（Round 37）。
硬件行为 INCONCLUSIVE：未烧录、未验证 ROM 缓冲复用在多器件搜索下的硬件行为、轮询标志合并在转换等待期间的硬件行为、以及零器件空转的硬件行为。

## 深度文档（Round 69）

### 原理

本页讲总线接法、一次读温的流程与读数的含义。PA0 是唯一的 1-Wire 数据线，所有传感器共用这一根线，靠 ROM 码区分。固件先用 `SEARCH ROM`（0xF0）做一次遍历，收集最多 4 个 ROM 码，顺序是搜索遍历的顺序，不是按地址排序。之后每只传感器单独处理：`MATCH ROM`（0x55）加上该传感器的 8 字节 ROM 码选中它，再发 `CONVERT T`（0x44）启动转换，等 1000 ms 后重新选中同一只传感器，发 `READ SCRATCHPAD`（0xBE）读回温度的两个字节。温度的原始值是 1/16 °C 的整数，代码换算成 1/10 °C 后打印，整数除法向零截断。

TIM2 每 1 秒触发一次中断，回调只置 `poll_pending`，主循环收到标志后逐只读温。读温的中间状态不打印：复位无应答时 `read_device_temp` 直接返回，该轮没有这一只传感器的输出。ROM 码的 CRC 不校验，配置字节不读，温度按默认分辨率处理。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据线 | 推挽输出带上拉，采样时切为输入带上拉 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| 器件 | DS18B20 | 最多 4 只，共用 PA0 一根数据线 |
| 定时 | TIM2 轮询 | 预分频 83，周期 999999，NVIC 优先级 `(2U, 0U)` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB（`stm32f407.ld`） |

上拉只用 PA0 的内部上拉，代码没有配置外部上拉电阻。八个实例中没有 `SystemClock_Config`；`ow_delay_us` 的注释按 84 MHz 估算（每微秒 42 次循环），复位默认时钟下延迟会按比例拉长，TIM2 的 1 秒周期也按 84 MHz 的算术写定。

### 关键参数与调优

- `OW_MAX_DEVICES` 上限为 4 只，超过时搜索在达到上限后停止，`devices=` 只报告已收集的只数。
- 转换等待固定为 `HAL_Delay(1000)`，每只传感器一次读温的耗时下限就是 1 秒加总线操作时间；多只传感器时一轮轮询的实际间隔大于 1 秒。
- `ow_delay_us` 的系数 42 与主频绑定：改主频时同步改系数，否则写、读时隙的微秒数全部偏离注释值。
- `print_u16` 固定输出 5 位零补数字加换行，`dev=`、`devices=` 与温度幅值共用这一格式。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，每只传感器一行 `found rom=` 加 8 个十六进制字节与空格，随后 `devices=NNNNN`；无传感器时再打印 `no device`。之后打印 `ds18b20-it polling`，每轮对每只传感器打印 `dev=NNNNN`、`rom=` 加 8 个字节、`temp_x10=` 加带符号的 5 位数字。`temp_x10` 除以 10 即摄氏温度。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `devices=00000` 与 `no device` | 总线无应答，或 PA0 接线错误 | 核对 PA0 接线与上拉，确认传感器供电 |
| 找到的只数少于实际只数 | 搜索上限 4 只，或 ROM 码残留污染后续搜索 | 先确认只数，再检查搜索前是否清零 ROM 缓冲 |
| 某只传感器某轮无输出 | 该轮复位无应答，`read_device_temp` 静默返回 | 检查该传感器接线，下一轮会重新尝试 |
| 温度值恒为同一数 | 转换未完成或读回的仍是上次值 | 核对转换等待与主频对时隙的影响 |
| 轮询间隔明显大于 1 秒 | 每只传感器固定等待 1000 ms | 以只数乘 1 秒估算一轮耗时 |

构建 VERIFIED（Round 37）。
硬件行为 INCONCLUSIVE：未烧录、未验证多只 DS18B20 共线搜索的硬件行为、转换等待与读回时序的硬件行为、以及内部上拉在真实总线下的硬件行为。

## 深度文档（Round 70）

### 原理

本页讲总线时隙的预算、搜索缓冲的复用与轮询标志的合并。`ow_delay_us` 按每微秒 42 次循环估算，注释按 84 MHz 写定；八个实例中没有 `SystemClock_Config`，复位默认时钟为 HSI 16 MHz 时，实际延迟按 84/16 = 5.25 倍拉长。按代码常数算，复位序列名义为 500 + 70 + 60 = 630 µs，应答采样在释放后 130 µs；写位名义为 10 + 60 + 10 = 80 µs，读位名义为 10 + 20 + 10 + 50 = 90 µs。主频不匹配时这些微秒数按比例偏离，写位与采样点是否仍落在器件时序窗口内需用示波器确认。

ROM 搜索把每个位用 `rom[...] |=` 累加进传入的缓冲。`main` 只在搜索循环前把 `rom` 清零一次，之后每次 `ow_search` 复用同一缓冲，上一只传感器的位不会被清掉；`last_discrepancy` 与 `last_family` 是 `ow_search` 内的静态变量，跨搜索保留。TIM2 每 1 秒触发一次中断，回调只置 `poll_pending` 布尔标志，`poll_count` 只增不读；转换等待固定 1000 ms，多只传感器一轮读温超过 1 秒时，中间的多个中断合并成一次待处理标志。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据线 | 推挽输出带上拉，采样时切为输入带上拉 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| 器件 | DS18B20 | 最多 4 只，共用 PA0 一根数据线 |
| 定时 | TIM2 轮询 | 预分频 83，周期 999999，NVIC 优先级 `(2U, 0U)` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB（`stm32f407.ld`） |

上拉只用 PA0 的内部上拉，代码没有配置外部上拉电阻。TIM2 的预分频 83 与周期 999999 按 84 MHz 算术写定，复位默认时钟下 1 秒周期同样按比例偏离。

### 关键参数与调优

- `OW_MAX_DEVICES` 上限为 4 只，超过时搜索在达到上限后停止，`devices=` 只报告已收集的只数。
- `ow_delay_us` 的系数 42 与主频绑定：改主频时同步改系数，否则写、读时隙的微秒数全部偏离注释值。
- 转换等待固定为 `HAL_Delay(1000)`，每只传感器一次读温的耗时下限就是 1 秒加总线操作时间；多只传感器时一轮轮询的实际间隔大于 1 秒。
- 温度原始值是 1/16 °C 的整数，换算为 1/10 °C 用整数除法向零截断；`print_u16` 固定输出 5 位零补数字加换行。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，每只传感器一行 `found rom=` 加 8 个十六进制字节与空格，随后 `devices=NNNNN`；无传感器时再打印 `no device`。之后打印 `ds18b20-it polling`，每轮对每只传感器打印 `dev=NNNNN`、`rom=` 加 8 个字节、`temp_x10=` 加带符号的 5 位数字。`temp_x10` 除以 10 即摄氏温度。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `devices=00000` 与 `no device` | 总线无应答，或 PA0 接线错误 | 核对 PA0 接线与上拉，确认传感器供电 |
| 找到的只数少于实际只数 | 搜索上限 4 只，或 ROM 缓冲未在每次搜索前清零 | 先确认只数，再检查搜索前是否清零 ROM 缓冲 |
| 某只传感器某轮无输出 | 该轮复位无应答，`read_device_temp` 静默返回 | 检查该传感器接线，下一轮会重新尝试 |
| 温度值恒为同一数 | 转换未完成或读回的仍是上次值 | 核对转换等待与主频对时隙的影响 |
| 轮询间隔明显大于 1 秒 | 每只传感器固定等待 1000 ms，多个中断合并为一次标志 | 以只数乘 1 秒估算一轮耗时 |

构建 VERIFIED（Round 37）。
硬件行为 INCONCLUSIVE：未烧录、未验证时隙微秒数在复位默认时钟下的硬件行为、ROM 缓冲复用的硬件行为、以及多只 DS18B20 共线搜索的硬件行为。

## 深度文档（Round 71）

### 原理

本页讲逐位 GPIO 重配置、固定位宽打印与搜索失败的不可区分性。`ow_read_bit` 与 `ow_write_bit` 每个时隙都要在输出与输入之间切换，`ow_set_input` 与 `ow_set_output` 每次都重新调用 `HAL_GPIO_Init` 配置 PA0。写时隙由拉低 10 µs、释放 60 µs、稳定 10 µs 组成，名义 80 µs；读时隙由拉低 10 µs、释放后 20 µs、切输入再 10 µs 采样、切回输出再 50 µs 组成，名义 90 µs。`HAL_GPIO_Init` 的执行开销落在这些微秒预算里，主频越低相对开销越大。打印全部用固定位宽：`print_u16` 恒发 5 位十进制加换行，所以 `dev=00000`、`devices=00002`、`temp_x10=00250` 都带前导零，负温度先发 `-` 再发 5 位绝对值。`ow_search` 返回 0 有两条路径：复位无 presence 应答，或某位两个器件都回 1。调用方只看返回值，无法区分总线空闲与器件故障。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | OneWire 总线 | 推挽输出带上拉 / 输入带上拉，高速；空闲高电平 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| TIM2 | 1 秒节拍 | 预分频 83，周期 999999，中断优先级 2 |
| 器件 | DS18B20 | 1-Wire，复位 presence、SEARCH ROM、MATCH ROM、CONVERT T、READ SCRATCHPAD |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_TIM_Base_MspInit` 使能 TIM2 时钟，`HAL_UART_MspInit` 只使能 USART2 时钟。PA0 与 PA2/PA3 的 GPIO 配置都在 `main.c` 里。`rom_table` 最多登记 4 只器件（`OW_MAX_DEVICES`），第 5 只起不再枚举。

### 关键参数与调优

- 每个时隙都重新 `HAL_GPIO_Init`，改用直接写 `GPIOA->MODER` 切换方向可省去重配置开销，但需自己维护上拉与输出电平。
- 固定 5 位打印便于按列对齐解析；改成变长打印需同步改解析脚本的字段宽度假设。
- 搜索失败不可区分：要定位总线故障需在 `ow_reset` 与 (1, 1) 分支分别打印不同原因。
- 器件上限 4 只由 `OW_MAX_DEVICES` 与 `rom_table` 尺寸决定，扩容需同时改宏与数组。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，随后每只器件一行 `found rom=XXXXXXXX`（8 个字节各 2 位十六进制加空格），再打印 `devices=0000N`，有器件时进入 `ds18b20-it polling`，每轮打印 `dev=0000i`、`rom=...`、`temp_x10=00250` 形式的行。无器件时打印 `no device` 后仍进入轮询空转。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 字段带前导零与预期不符 | `print_u16` 固定 5 位 | 按 5 位字段解析，或改打印函数 |
| 搜索失败分不清原因 | 无 presence 与 (1, 1) 都返回 0 | 在两条失败路径分别打印原因 |
| 时隙抖动随主频变化 | 每位 `HAL_GPIO_Init` 开销落在时隙内 | 改为直接写 `MODER` 切换方向 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 71，`arm-none-eabi-size`：text 60316，data 9，bss 1220，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证逐位 GPIO 重配置与固定位宽打印在真实 1-Wire 总线上的硬件行为。

## 深度文档（Round 72）

### 原理

本页讲轮询时延预算与温度换算的截断。TIM2 预分频 83、周期 999999 是按 84 MHz 定时器时钟设计的 1 秒节拍；复位默认时钟为 HSI 16 MHz、APB 预分频 1，定时器时钟 16 MHz 除以 84 得约 190476 Hz，999999 个计数约 5.25 秒，节拍被拉长 5.25 倍。`HAL_TIM_PeriodElapsedCallback` 只把 `poll_pending` 置 1，`poll_count` 递增后从未打印；轮询期间若节拍再次到来，布尔标志合并成一次待处理，计数值不会累积。每个器件的 `read_device_temp` 要做两次复位、两次 MATCH ROM（各 8 字节）、一次 CONVERT T 后 `HAL_Delay(1000)`，再读 2 字节 scratchpad，所以 N 只器件一轮至少 N 秒，`poll_pending` 的实际间隔是节拍加转换等待。温度换算 `temp_x10 = (temp_x16 * 10) / 16` 是整数除法，向零截断：原始值 401（25.0625 °C）得到 250 而不是 251，原始值 -1 得到 0 而不是 -1，原始值 -880 得到 -550。表达式先提升为 `int` 再截断回 `int16_t`，原始值全量程 -2048 至 32767 对应 -1280 至 20479，代码不做范围检查。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | OneWire 总线 | 推挽输出带上拉 / 输入带上拉，高速；空闲高电平 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，中断优先级 2 |
| 器件 | DS18B20 | 1-Wire，复位 presence、SEARCH ROM、MATCH ROM、CONVERT T、READ SCRATCHPAD |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_TIM_Base_MspInit` 使能 TIM2 时钟，`HAL_UART_MspInit` 只使能 USART2 时钟。PA0 与 PA2/PA3 的 GPIO 配置都在 `main.c` 里。`ow_delay_us` 按 84 MHz 估算每 `__NOP` 约 2 个周期（`us * 42U`），复位默认时钟下实际延时同样拉长 5.25 倍。`rom_table` 最多登记 4 只器件（`OW_MAX_DEVICES`），第 5 只起不再枚举。

### 关键参数与调优

- TIM2 预分频 83 编码了 84 MHz 定时器时钟的假设：复位默认时钟下节拍是 5.25 秒，要恢复 1 秒需把预分频改为 15（16 MHz / 16 = 1 MHz）或配置系统时钟。
- `poll_pending` 是布尔合并标志：轮询耗时超过节拍时中间的节拍会被合并丢弃，`poll_count` 递增但从未打印。
- 温度换算向零截断：负温度的绝对值恒不大于真实值，解析时不要按向下取整修正。
- 每只器件固定等待 1000 ms：器件数增加时一轮耗时线性增加，轮询间隔随之拉长。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，随后每只器件一行 `found rom=XXXXXXXX`，再打印 `devices=0000N` 与 `ds18b20-it polling`，之后每轮打印 `dev=0000i`、`rom=...`、`temp_x10=00250` 形式的行。无器件时打印 `no device` 后仍进入轮询循环，循环内不打印任何温度行。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 轮询间隔明显大于 1 秒 | TIM2 预分频按 84 MHz 设计，复位时钟下节拍为 5.25 秒 | 把预分频改为 15，或配置系统时钟到 84 MHz |
| 温度读数比真实值低一个单位 | `temp_x10` 整数除法向零截断 | 按向零截断解释读数，必要时改用四舍五入换算 |
| 器件数多时轮询越来越慢 | 每只器件固定 `HAL_Delay(1000)` 转换等待 | 按器件数预留轮询预算，或缩短转换等待 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 72，`arm-none-eabi-size`：text 60316，data 9，bss 1220，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证轮询时延预算与温度截断换算在真实 1-Wire 总线上的硬件行为。

## 深度文档（Round 73）

### 原理

本页讲 scratchpad 只读前两字节与固定转换等待。`read_device_temp` 发 `READ SCRATCHPAD`（`0xBE`）后只读两个字节：`low` 与 `high`，组装成 `int16_t temp_x16` 再换算成 `temp_x10`。scratchpad 后面的字节（温度分辨率、配置字与 CRC）从未被读出，代码不检查 CRC，也不读取分辨率设置，温度换算按 12 位分辨率的 1/16 °C 步进解释。转换等待是写死的 `HAL_Delay(1000)`：12 位分辨率的标称最大转换时间为 750 ms，固定等 1000 ms 留有 250 ms 余量，所以分辨率在 9 至 12 位之间变化时等待都足够，但代码对分辨率本身不做任何确认。每只器件的流程是两次复位、两次 MATCH ROM、一次 CONVERT T 加 1000 ms 等待、一次 READ SCRATCHPAD 只读 2 字节，所以一轮轮询的耗时随器件数线性增加，器件数上限 4 只时单轮至少 4 秒。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | OneWire 总线 | 推挽输出带上拉 / 输入带上拉，高速；空闲高电平 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，中断优先级 2 |
| 器件 | DS18B20 | 1-Wire，复位 presence、SEARCH ROM、MATCH ROM、CONVERT T、READ SCRATCHPAD |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_TIM_Base_MspInit` 使能 TIM2 时钟，`HAL_UART_MspInit` 只使能 USART2 时钟。PA0 与 PA2/PA3 的 GPIO 配置都在 `main.c` 里。`ow_delay_us` 按 84 MHz 估算每 `__NOP` 约 2 个周期（`us * 42U`），复位默认时钟下实际延时同样拉长 5.25 倍。`rom_table` 最多登记 4 只器件（`OW_MAX_DEVICES`），第 5 只起不再枚举。

### 关键参数与调优

- 只读 scratchpad 前 2 字节：要校验数据需再读 8 个字节并验算 CRC，当前读数没有完整性校验。
- 转换等待固定 1000 ms：比 12 位标称最大转换时间 750 ms 多 250 ms，缩短等待前先确认器件分辨率。
- 分辨率按 12 位解释：换成低分辨率器件时换算步进不变，读数精度随之下降。
- 每只器件单独转换：器件数增加时轮询间隔线性变长，批量转换需改成 SKIP ROM 广播。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，随后每只器件一行 `found rom=XXXXXXXX`，再打印 `devices=0000N` 与 `ds18b20-it polling`，之后每轮打印 `dev=0000i`、`rom=...`、`temp_x10=00250` 形式的行。无器件时打印 `no device` 后仍进入轮询循环，循环内不打印任何温度行。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 温度读数为上电默认值 85.0 °C | 转换未完成就读 scratchpad，或分辨率高于等待假设 | 确认 `HAL_Delay(1000)` 位于 CONVERT T 之后再读 |
| 读数偶发跳变且无任何提示 | CRC 从未读取，损坏的 scratchpad 被直接换算 | 读满 9 个 scratchpad 字节并验算 CRC |
| 轮询间隔随器件数变长 | 每只器件固定等待 1000 ms 且单独转换 | 按器件数预留轮询预算，或改用 SKIP ROM 广播转换 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 73，`arm-none-eabi-size`：text 60316，data 9，bss 1220，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 scratchpad 只读前两字节与固定 1000 ms 转换等待在真实 1-Wire 总线上的硬件行为。

## 深度文档（Round 74）

### 原理

本页讲 ROM 搜索的静态状态与时序预算。`ow_search` 的 `last_discrepancy` 与 `last_family` 是函数作用域静态量，跨调用保留上一次搜索的分支位置；`rom` 缓冲由 `main` 在枚举循环前只清零一次，`ow_search` 每位用 `rom[...] |= search_direction << ...` 累加，不在单次搜索内清零。`ow_write_byte` 与 `ow_read_byte` 均按 LSB 先行：写位槽为拉低 10 µs、可选释放、等待 60 µs、拉高 10 µs，共约 80 µs；读位槽为拉低 10 µs、释放后 20 µs 再采样、切输入、再 10 µs 采样，收尾 `ow_set_output` 后等 50 µs，共约 90 µs。`ow_reset` 拉低 500 µs、释放 70 µs、切输入后 60 µs 采样 presence。`HAL_TIM_PeriodElapsedCallback` 只做 `poll_count++` 与 `poll_pending = 1U`，`poll_count` 全程无人读取；轮询期间新到的节拍只把 `poll_pending` 保持为 1，一轮读完后合并成一次触发。TIM2 预分频 83、周期 999999，注释按 84 MHz 写成 1 MHz 节拍、1 s 周期，复位默认时钟下实际节拍为 5.25 s。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | OneWire 总线 | 推挽输出带上拉 / 输入带上拉，高速；空闲高电平 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | `GPIO_AF7_USART2`，推挽，高速，不上拉；本例只发送 |
| TIM2 | 轮询节拍 | 预分频 83，周期 999999，中断优先级 2 |
| 器件 | DS18B20 | 1-Wire，复位 presence、SEARCH ROM、MATCH ROM、CONVERT T、READ SCRATCHPAD |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_TIM_Base_MspInit` 使能 TIM2 时钟，`HAL_UART_MspInit` 只使能 USART2 时钟。PA0 与 PA2/PA3 的 GPIO 配置都在 `main.c` 里。`ow_delay_us` 按 84 MHz 估算每 `__NOP` 约 2 个周期（`us * 42U`）。`rom_table` 最多登记 4 只器件（`OW_MAX_DEVICES`）。

### 关键参数与调优

- `last_discrepancy`/`last_family` 跨调用保留：枚举中途复位或热插拔后需重新初始化，否则搜索从旧分支继续。
- `rom` 只在循环前清零一次：要让每次搜索从干净缓冲开始，需在每次 `ow_search` 调用前重写 8 个字节。
- `poll_pending` 合并节拍：轮询耗时超过节拍时触发次数会少于节拍次数，`poll_count` 读不到也不影响行为。
- 位槽时序按 84 MHz 估算：复位默认时钟下每个 `__NOP` 循环的实际时长同比例拉长。

### 预期输出与故障排查

预期输出：`ds18b20-it start`，随后每只器件一行 `found rom=XXXXXXXX`，再打印 `devices=0000N` 与 `ds18b20-it polling`，之后每轮打印 `dev=0000i`、`rom=...`、`temp_x10=00250` 形式的行。无器件时打印 `no device` 后仍进入轮询循环，循环内不打印任何温度行。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 枚举到重复或错误的 ROM | `rom` 缓冲跨搜索累加且未按位清零 | 在每次搜索前重写 `rom` 的 8 个字节 |
| 轮询间隔明显大于 1 秒 | TIM2 预分频按 84 MHz 设计，复位时钟下节拍为 5.25 秒 | 把预分频改为 15，或配置系统时钟到 84 MHz |
| 温度读数出现时序错误 | 位槽延时按 84 MHz 估算，实际时钟不同 | 按实际主频复核 `ow_delay_us` 的 42 倍系数 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 74，`arm-none-eabi-size`：text 60316，data 9，bss 1220，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 ROM 搜索静态状态与位槽时序预算在真实 1-Wire 总线上的硬件行为。

## 深度文档（Round 75）

### 原理

本页讲温度解码与轮询节律。`read_device_temp` 用 MATCH ROM（0x55）选中单个器件，发 CONVERT T（0x44）后 `HAL_Delay(1000)` 等待，再 MATCH ROM 发 READ SCRATCHPAD（0xBE）读回低字节与高字节，拼成 `int16_t temp_x16` 后按 `(temp_x16 * 10) / 16` 换算成 0.1 ℃ 定点值，整数除法向零截断。每个器件依次单独转换，不是总线广播：`device_count` 个器件每次轮询要串行等待，轮询周期实际是 1 秒加每器件约 1 秒。`TIM2` 的 Period 999999 与预分频 83 构成 1 秒节拍，`HAL_TIM_PeriodElapsedCallback` 只做 `poll_count++` 与 `poll_pending = 1U`，主循环以 10 ms 轮询消费标志，节拍到来期间的多次触发只保留一个待处理标志。`print_u16` 固定输出 5 位零填充数字，负温度先打印 `-` 再打印绝对值。`ow_delay_us` 按每循环约 2 个周期、42 周期/微秒换算，注释假设 84 MHz 系统时钟。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据线 | 推挽输出/输入切换，上拉，高速 |
| PA2 / PA3 | USART2 TX / RX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| 器件 | DS18B20 | 1-Wire，ROM 搜索上限 `OW_MAX_DEVICES` 4 个 |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld` |
| 串口 | 调试输出 | 115200 8N1，无流控，`HAL_UART_Transmit` 阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟，`HAL_TIM_Base_MspInit` 使能 TIM2 时钟；PA0 与 UART 引脚在 `main.c` 的 `ow_gpio_init` 与 `uart_init` 中配置。`main.c` 无 `SystemClock_Config`，`ow_delay_us` 的 42 周期/微秒换算需对照实际系统时钟复核。

### 关键参数与调优

- 转换等待 `HAL_Delay(1000)`：12 位分辨率的最长转换时间是 750 ms，1000 ms 留有余量，改分辨率时同步调整等待。
- 轮询节律由 TIM2 1 秒节拍加串行转换决定：多器件时实际报告间隔超过 1 秒，`poll_pending` 只保证每节拍处理一次。
- `temp_x10` 向零截断：负温度的显示值比真实值偏高最多 0.1 ℃，比较精度时按截断口径解读。
- `ow_delay_us` 的 42 周期/微秒假设 84 MHz：时钟不符时位槽时序整体漂移，先确认系统时钟再调微秒数。

### 预期输出与故障排查

预期输出：先打印 `ds18b20-it start`，逐个打印 `found rom=XX ...`，再打印 `devices=N`，随后打印 `ds18b20-it polling`，每轮逐器件打印 `dev=00000 rom=...` 与 `temp_x10=NNNNN`（负值带 `-`）。无器件时打印 `no device` 后仍进入轮询。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 温度恒为 `8500` 量级 | 转换等待不足，读到未转换的寄存器初值 | 保持 `HAL_Delay(1000)` 或按分辨率确认等待时长 |
| 报告间隔远大于 1 秒 | 器件数多，串行转换叠加 | 按器件数估算周期，必要时改用总线广播转换 |
| 读不到器件 | 位槽时序漂移，系统时钟与 42 周期/微秒假设不符 | 先确认系统时钟，再复核 `ow_delay_us` 换算 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 75，`arm-none-eabi-size`：text 60316，data 9，bss 1220，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证温度解码与轮询节律在真实 1-Wire 总线上的硬件行为。

## 深度文档（Round 76）

### 原理

本页讲 1-Wire 位槽的时序预算与 ROM 搜索的状态。写 0 位槽拉低 10 µs 后保持 60 µs，再释放 10 µs；写 1 位槽拉低 10 µs 后立即释放，再等待 60 µs 与 10 µs，两者总长都是 80 µs。读位槽拉低 10 µs 后释放，等待 20 µs 后切到输入，再等 10 µs 采样，随后恢复输出并等待 50 µs，采样点落在释放后约 30 µs 处。复位把线拉低 500 µs，释放后等 70 µs 再切输入，等 60 µs 采样在场脉冲，采样点在释放后约 130 µs 处。写与读都是低位优先，8 位一字节。`ow_set_input` 与 `ow_set_output` 每次位操作都重新初始化 PA0 的 GPIO 模式，时序由 `ow_delay_us` 的忙等待承担，`us * 42` 的换算假设每个 `__NOP` 循环约 2 个周期、系统时钟 84 MHz，循环自身的开销未计入。ROM 搜索遍历 64 位，`last_discrepancy` 与 `last_family` 是函数内静态量，在一次上电的多次搜索间持续；`ow_search` 只把选中位用 `|=` 累加进 `rom`，`main` 的 `rom` 缓冲只在进入搜索循环前清零一次，第二次及以后的搜索会残留上一轮的 1 位。`read_device_temp` 在复位失败时直接返回，不打印任何提示。`poll_count` 在 TIM2 中断里递增，但全程序没有读它。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA0 | 1-Wire 数据线 | 推挽输出/输入切换，上拉，高速，空闲置高 |
| PA2 / PA3 | USART2 TX / RX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| 器件 | DS18B20 | 1-Wire，ROM 搜索上限 `OW_MAX_DEVICES` 4 个 |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld`（FLASH 1 MiB / RAM 128 KiB，栈 0x400） |
| 串口 | 调试输出 | 115200 8N1，无流控，`HAL_UART_Transmit` 阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟，`HAL_TIM_Base_MspInit` 使能 TIM2 时钟；PA0 与 UART 引脚在 `main.c` 的 `ow_gpio_init` 与 `uart_init` 中配置。`main.c` 无 `SystemClock_Config`，`ow_delay_us` 的 42 周期/微秒换算需对照实际系统时钟复核。`CMakeLists.txt` 链接 `stm32f4xx_hal_tim.c` 与 `stm32f4xx_hal_tim_ex.c`。

### 关键参数与调优

- 位槽总长 80 µs（写）与约 90 µs（读）是 1-Wire 标准时序的下限附近：`ow_delay_us` 的系数偏小会让位槽整体缩短，先确认系统时钟再调微秒数。
- ROM 搜索上限 4 个：`device_count` 达到上限就停止搜索，总线上有更多器件时其余器件不报告。
- `poll_pending` 只保留一个待处理标志：轮询处理耗时超过 1 秒节拍时，中断只会把标志再置 1，不会排队补做。
- 转换等待 `HAL_Delay(1000)` 对 12 位分辨率留有余量：改分辨率时同步调整等待，12 位最长转换时间 750 ms。
- `print_u16` 固定输出 5 位零填充：`temp_x10` 的绝对值超过 99999 时按位取模显示，正常温度范围（-550 到 1250）内不会触发。

### 预期输出与故障排查

预期输出：先打印 `ds18b20-it start`，逐个打印 `found rom=XX ...`，再打印 `devices=N`，随后打印 `ds18b20-it polling`，每轮逐器件打印 `dev=00000 rom=...` 与 `temp_x10=NNNNN`（负值带 `-`）。无器件时打印 `no device` 后仍进入轮询。某次复位失败的器件当轮不输出任何行。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 第二台起的 ROM 与标签不符 | `rom` 缓冲只做 `|=` 累加且未在每轮搜索前清零 | 每轮搜索前把 `rom` 清零再调用 `ow_search` |
| 读不到器件或时序错误 | 位槽延时按 84 MHz 估算，实际时钟不同 | 按实际主频复核 `ow_delay_us` 的 42 倍系数 |
| 某轮某个器件整行缺失 | `read_device_temp` 复位失败时静默返回 | 在复位失败分支加提示打印，或检查总线接线 |
| 温度恒为 `8500` 量级 | 转换等待不足，读到未转换的寄存器初值 | 保持 `HAL_Delay(1000)` 或按分辨率确认等待时长 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 76，`arm-none-eabi-size`：text 60316，data 9，bss 1220，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证位槽时序预算与 ROM 搜索状态在真实 1-Wire 总线上的硬件行为。
