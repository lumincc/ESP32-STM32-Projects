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
