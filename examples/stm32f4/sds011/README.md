# sds011 — STM32F407 SDS011 laser dust sensor

## 目的

Receive SDS011 PM2.5 / PM10 data frames over USART1 using
interrupt-driven receive, validate the frame checksum, and
print the concentrations as 0.1 µg/m³ units.

## 原理

PA9/PA10 are `GPIO_AF7_USART1` at 9600 8N1. The sensor
streams 10-byte data frames autonomously (about once per
second in query mode or continuously in reporting mode):

```
AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB
```

`HAL_UART_Receive_IT` arms a one-byte receive; the
`USART1_IRQHandler`/`HAL_UART_RxCpltCallback` pair collects
bytes into a 10-byte frame buffer, resynchronizing on the
0xAA header byte. `process_frame()` checks the header
(0xAA/0xC0), the trailer (0xEB), and the checksum (sum of
bytes 1-6, stored at byte 7), then decodes the
little-endian PM2.5 (bytes 2-3) and PM10 (bytes 4-5)
values in 0.1 µg/m³ units. Invalid frames print
`bad frame`. Independent rewrite; no reference
implementation was copied.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX | PA9 | SDS011 RX |
| USART1 RX | PA10 | SDS011 TX |

## 预期行为

After flashing, UART prints `sds011 ready`, then per frame
`pm25_x10=NNNNN` and `pm10_x10=NNNNN` (divide by 10 for
µg/m³), or `bad frame` for corrupt frames.

## 构建

```sh
cmake -S examples/stm32f4/sds011 -B build/sds011 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/sds011
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
SDS011 module on PA9/PA10 (9600 8N1) and check the PM readings.

## 状态

Build VERIFIED (Round 41). Hardware INCONCLUSIVE — SDS011
availability was not confirmed and flashing/reading were
not run.

## 深度文档（Round 47）

### 原理

`sds011` 用 USART1 中断接收 SDS011 的 10 字节数据帧：
`AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB`，
PM2.5/PM10 为小端 `uint16`（单位 0.1 µg/m³）。接收回调在
`frame_index == 0` 时只接受 `0xAA` 开头，其余字节一律丢弃，
实现帧同步；集满 10 字节后置 `frame_ready`，主循环调用
`process_frame` 校验帧头 `0xAA`、命令 `0xC0`、帧尾 `0xEB`
与校验和（字节 1–6 累加等于字节 7），通过后打印
`pm25_x10` / `pm10_x10`，不通过打印 `bad frame`。波特率
9600（SDS011 出厂默认），与 115200 的其它 UART 实例不同。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART1 TX | PA9 (`GPIO_AF7_USART1`) | 9600 8N1 |
| USART1 RX | PA10 (`GPIO_AF7_USART1`) | 中断接收 |
| 器件 | SDS011 空气质量传感器 | 9600 8N1，10 字节帧 |

UART 参数：9600、8 数据位、1 停止位、无校验、
`UART_HWCONTROL_NONE`，`HAL_NVIC_SetPriority(USART1_IRQn, 2U, 0U)`。

### 关键参数与调优

- 帧同步只看 `0xAA`：噪声字节会被丢弃直到下一个 `0xAA`，
  但若噪声里恰好出现 `0xAA`，随后 9 字节会被当作帧并
  在校验阶段被拒绝——`bad frame` 计数即反映这种情况。
- 校验和用 `uint8_t` 累加：字节 1–6 之和超过 255 时自然
  回绕，与 SDS011 的校验定义一致（模 256 求和）。
- `frame_ready` 与 `frame_index` 在中断回调里写、主循环里
  读：`frame_ready` 是普通 `uint8_t` 而非 `volatile`，
  单核下因主循环每 10 ms 轮询一次通常能读到新值，
  但严格来说应声明 `volatile` 防止编译器缓存。
- 接收回调每次都重新武装 `HAL_UART_Receive_IT`：缺失这一步
  只收到第一个字节；本例在 `0xAA` 丢弃分支里也重新武装。
- SDS011 帧率约 1 Hz：主循环 10 ms 轮询足够及时处理，
  无需在中断里解析。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每秒打印一组 `pm25_x10=` /
`pm10_x10=`；帧损坏时打印 `bad frame`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 无任何帧 | 波特率/接线错误 | 核对 9600 8N1 与 PA9/PA10 |
| 频繁 `bad frame` | 校验和或帧尾不匹配 | 检查帧格式与波特率 |
| 只收到部分帧 | 接收未重新武装 | 确认每个分支都 `HAL_UART_Receive_IT` |
| 数值明显偏大 | 字节序颠倒 | 确认低字节在前的小端解码 |
| 数值恒为 0 | 传感器未预热/无采样 | 等待传感器预热后观察 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证。

## 深度文档（Round 48）

### 原理

本页复盘帧解析的状态机细节：接收回调按 `frame_index` 分
两个状态——`frame_index == 0` 时只接受 `0xAA`，其余字节
直接丢弃并重新武装接收（同步状态）；`frame_index > 0` 时
无条件收字节并推进索引，集满 10 字节后 `frame_index` 复位
为 0、`frame_ready` 置 1（收集状态）。`process_frame` 在
主循环里做三重校验：帧头 `0xAA`、命令 `0xC0`、帧尾 `0xEB`，
再用 `frame_checksum_ok` 校验字节 1–6 的 `uint8_t` 累加和
等于字节 7。帧内字节 6、7 是保留字段（本例恒为 0），
校验和计算包含它们，因此即使保留字段被写非零，校验
仍按定义计算。PM2.5/PM10 各占 2 个字节，低字节在前，
`frame[2]`/`frame[3]` 与 `frame[4]`/`frame[5]` 分别解码。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART1 TX | PA9 (`GPIO_AF7_USART1`) | 9600 8N1 |
| USART1 RX | PA10 (`GPIO_AF7_USART1`) | 中断接收 |
| 器件 | SDS011 空气质量传感器 | 9600 8N1，10 字节帧 |

UART 参数：9600、8 数据位、1 停止位、无校验、
`UART_HWCONTROL_NONE`，`HAL_NVIC_SetPriority(USART1_IRQn, 2U, 0U)`。

### 关键参数与调优

- 9600 波特率的帧间隔：10 字节帧约 10.4 ms，传感器
  帧率约 1 Hz，主循环 10 ms 轮询足够及时处理；若把
  轮询延时改大，`frame_ready` 仍只置 1 不计数，快速
  连续帧会覆盖上一帧——本例靠 1 Hz 帧率避免此问题。
- 同步状态的丢弃策略：非 `0xAA` 字节丢弃后立即重新武装，
  噪声中出现的假 `0xAA` 会进入收集状态，随后 9 字节被
  当作帧并在校验阶段拒绝；`bad frame` 的出现率即反映
  噪声水平，正常链路上应为 0。
- 校验和的 `uint8_t` 回绕：字节 1–6 之和超过 255 时
  自然回绕，与 SDS011 的校验定义（模 256）一致；改用
  `uint16_t` 累加再比较会误判所有和 > 255 的帧。
- `frame_ready` 非 `volatile`：中断回调写、主循环读，
  单核下每 10 ms 轮询一次通常能读到新值，但严格来说
  应声明 `volatile`；`frame` 数组本身在主循环处理完
  后才会被下一帧覆盖，1 Hz 帧率下无竞态。
- 保留字节 6、7 的处理：`process_frame` 不检查字节 6、7
  的值，只校验字节 7（校验和）与字节 6 是否参与累加；
  某些固件版本在保留字段写非零时仍应接受帧。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每秒打印一组 `pm25_x10=` /
`pm10_x10=`；帧损坏时打印 `bad frame`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 无任何帧 | 波特率/接线错误 | 核对 9600 8N1 与 PA9/PA10 |
| 频繁 `bad frame` | 校验和或帧尾不匹配 | 检查帧格式与波特率 |
| 只收到部分帧 | 接收未重新武装 | 确认每个分支都 `HAL_UART_Receive_IT` |
| 数值明显偏大 | 字节序颠倒 | 确认低字节在前的小端解码 |
| 数值恒为 0 | 传感器未预热/无采样 | 等待传感器预热后观察 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证。

## 深度文档（Round 49）

### 原理

本页分析接收回调的竞态与帧覆盖风险：`frame_index` 与
`frame` 数组在中断回调里写、主循环里读，`frame_ready`
是普通 `uint8_t`（非 `volatile`）。单核下主循环每 10 ms
轮询一次，传感器帧率约 1 Hz，`frame_ready` 置位后 10 ms
内必被处理，下一帧不会覆盖上一帧——这是本例能工作的
隐含前提。若帧率提高到 > 100 Hz，主循环处理完一帧前
下一帧已集满，`frame` 会被覆盖，`process_frame` 读到
混合帧并在校验阶段被拒绝。`frame_ready` 只置 1 不计数，
快速连续帧只保留最后一帧。`process_frame` 在主循环里
做三重校验（帧头、命令、帧尾）与校验和，失败打印
`bad frame`。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART1 TX | PA9 (`GPIO_AF7_USART1`) | 9600 8N1 |
| USART1 RX | PA10 (`GPIO_AF7_USART1`) | 中断接收 |
| 器件 | SDS011 空气质量传感器 | 9600 8N1，10 字节帧 |

UART 参数：9600、8 数据位、1 停止位、无校验、
`UART_HWCONTROL_NONE`，`HAL_NVIC_SetPriority(USART1_IRQn, 2U, 0U)`。

### 关键参数与调优

- `frame_ready` 非 `volatile`：中断回调写、主循环读，
  单核下每 10 ms 轮询一次通常能读到新值，但严格来说
  应声明 `volatile`；`frame` 数组本身在主循环处理完
  后才会被下一帧覆盖，1 Hz 帧率下无竞态。
- 帧覆盖风险：`frame_ready` 只置 1 不计数，快速连续帧
  只保留最后一帧；帧率 > 100 Hz 时应改用双缓冲或
  帧队列，主循环处理完一帧前不覆盖当前帧。
- 同步状态的丢弃策略：非 `0xAA` 字节丢弃后立即重新武装，
  噪声中出现的假 `0xAA` 会进入收集状态，随后 9 字节被
  当作帧并在校验阶段拒绝；`bad frame` 的出现率即反映
  噪声水平，正常链路上应为 0。
- 校验和的 `uint8_t` 回绕：字节 1–6 之和超过 255 时
  自然回绕，与 SDS011 的校验定义（模 256）一致；改用
  `uint16_t` 累加再比较会误判所有和 > 255 的帧。
- 9600 波特率的帧间隔：10 字节帧约 10.4 ms，传感器
  帧率约 1 Hz，主循环 10 ms 轮询足够及时处理；若把
  轮询延时改大，快速连续帧会覆盖上一帧。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每秒打印一组 `pm25_x10=` /
`pm10_x10=`；帧损坏时打印 `bad frame`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 无任何帧 | 波特率/接线错误 | 核对 9600 8N1 与 PA9/PA10 |
| 频繁 `bad frame` | 校验和或帧尾不匹配 | 检查帧格式与波特率 |
| 只收到部分帧 | 接收未重新武装 | 确认每个分支都 `HAL_UART_Receive_IT` |
| 数值明显偏大 | 字节序颠倒 | 确认低字节在前的小端解码 |
| 数值恒为 0 | 传感器未预热/无采样 | 等待传感器预热后观察 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证。

## 深度文档（Round 50）

本页复盘 9600 波特率下的帧时长与主循环轮询
的覆盖关系：中断逐字节收帧，主循环以 10 ms
周期处理已收满的帧。

### 原理

`uart_init` 把 USART1 配为 9600 8N1，使能
`USART1_IRQn`，并以 `HAL_UART_Receive_IT`
武装 1 字节接收。`HAL_UART_RxCpltCallback`
每收到一字节就写入 `frame` 并递增
`frame_index`；集满 `SDS011_FRAME_LEN` 即
10 字节后复位索引、置 `frame_ready = 1U`，
再重新武装接收。帧格式为 `AA C0 pm25_lo
pm25_hi pm10_lo pm10_hi 00 00 checksum EB`，
PM2.5 与 PM10 为小端 `uint16`，单位
0.1 µg/m³。主循环检查 `frame_ready`，清零
后调用 `process_frame`，再 `HAL_Delay(10)`。

9600 波特率下每个字节约 1.04 ms，整帧约
10.4 ms，与主循环 10 ms 延时接近。帧率提高
到与轮询周期相当时，`frame_ready` 会被合并，
`frame` 可能在 `process_frame` 读完前被覆盖。

`frame_ready` 与 `frame_index` 都是普通
`static uint8_t`，没有 `volatile`；只有
`rx_byte` 是 `volatile`，编译器可能缓存
主循环对 `frame_ready` 的读取。`frame_checksum_ok`
用 `uint8_t` 累加 `f[1]` 到 `f[6]`，包含保留
字节 `f[6]`，并与 `f[7]` 比较。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，9600 8N1，中断接收 |
| 器件 | SDS011 | 10 字节数据帧，`AA C0 ... EB` |
| 帧长 | `SDS011_FRAME_LEN` | 10 字节，含帧头与帧尾 |
| 主循环 | 轮询周期 | `HAL_Delay(10)` |

### 关键参数与调优

- 帧时长决定轮询余量：10 字节帧约 10.4 ms，
  10 ms 延时加处理时间通常只够处理 1 Hz
  量级的帧。提高帧率前先量 `process_frame`
  的阻塞打印耗时，处理时间超过帧间隔时
  应改用双缓冲或帧队列。
- `frame_ready` 是布尔标志，不计数：连续两帧
  在处理前到达时只保留最后一帧。需要可靠
  计数时应改为递增计数器。
- 每个回调分支都重新武装接收：非 `0xAA`
  字节丢弃后立即重新武装，集满 10 字节
  后也重新武装。任何分支漏掉
  `HAL_UART_Receive_IT` 都会让接收停止。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每秒打印一组
`pm25_x10=` / `pm10_x10=`；帧损坏时打印
`bad frame`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 收满帧后主循环无反应 | `frame_ready` 无 `volatile` 被缓存 | 把 `frame_ready` 声明为 `volatile` |
| 帧率提高后丢帧 | `frame` 在处理前被新帧覆盖 | 改用双缓冲或帧队列 |
| 保留字节非零后频繁 `bad frame` | `f[6]` 计入校验和 | 按 `f[1]` 到 `f[6]` 重新计算期望值 |
| 接收在某字节后停止 | 某分支漏掉重新武装 | 确认每个回调分支都调用 `HAL_UART_Receive_IT` |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证 9600 波特率帧时序与高帧率覆盖。

## 深度文档（Round 51）

本页核算 9600 波特率的帧时序与主循环调度：帧长约 10.4 ms 与 10 ms 轮询周期几乎相等，且打印本身走同一条 9600 串口。

### 原理

9600 8N1 每字节占 10 位（1 起始位、8 数据位、1 停止位），
约 1.04 ms/字节，`SDS011_FRAME_LEN` 为 10 的整帧约 10.4 ms。
接收走中断：`HAL_UART_Receive_IT` 武装 1 字节，
`HAL_UART_RxCpltCallback` 每收到一字节就写入
`frame[frame_index]` 并递增索引，集满 10 字节后把索引
复位、置 `frame_ready = 1U`，再重新武装接收。主循环检查
`frame_ready`，清零后调用 `process_frame`，然后
`HAL_Delay(10)`。轮询周期 10 ms 与帧长 10.4 ms 几乎相等，
调度余量只剩处理本身的时间。传感器通常以约 1 Hz 发帧，
平均负载不高，但余量判断不能只看帧间隔。

`process_frame` 的打印也走同一条 9600 串口。`uart_write`
与 `print_u16` 用 `uart_handle` 阻塞发送：`pm25_x10=` 与
`pm10_x10=` 两行共约 22 字节，约 23 ms，期间中断仍在填充
下一帧。`frame_ready` 是布尔标志而非计数，打印阻塞期间
集满的帧只保留最后一帧，`frame` 可能在 `process_frame`
读完前被覆盖。

同步靠 `frame_index == 0U` 的状态：索引为 0 时收到非
`0xAA` 字节就丢弃并立即重新武装，下一帧的 `0xAA` 到来时
重新对齐。索引大于 0 时所有字节都按数据存入，包括值域
里的 `0xAA`。某字节丢失后，剩余字节仍会把 `frame` 填满
10 个，`frame_ready` 置位，`process_frame` 靠帧头 `0xAA`、
帧型 `0xC0`、帧尾 `0xEB` 与校验和兜底，打印 `bad frame`。

校验和按代码实现是 `frame_checksum_ok` 把 `f[1]` 到
`f[6]` 累加进 `uint8_t` 再与 `f[7]` 比较：保留字节
`f[6]` 计入求和，比较对象是 `f[7]`。注释里的帧布局是
`AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB`，
校验和在 `f[8]`，而代码从不读取 `f[8]`。发送方若按注释
布局放置校验和，比较会落到保留字节 `f[7]` 上，除非求和
恰好为 0，否则判为 `bad frame`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，9600 8N1，中断接收 |
| 器件 | SDS011 | 10 字节数据帧，`AA C0 ... EB` |
| 帧长 | `SDS011_FRAME_LEN` | 10 字节，约 10.4 ms |
| 主循环 | 轮询周期 | `HAL_Delay(10)` |

### 关键参数与调优

- 波特率由传感器决定，9600 是设备侧固定值。把 MCU 侧改到 115200 时整帧约 0.87 ms，但采样点与传感器错位，帧被同步丢弃或判为 `bad frame`，提速没有意义。
- 10 ms 轮询周期略小于 10.4 ms 帧长，处理与打印耗时才是真正的调度约束。打印走同一串口时每帧约 23 ms 的阻塞，帧率提高后先出现覆盖再出现丢帧。
- `frame_ready` 是布尔标志：两帧在处理前到达时只保留最后一帧。需要可靠计数时应改为递增计数器或双缓冲。
- 校验和比较对象为 `f[7]`，`f[8]` 不参与任何检查。改校验规则前先按实际帧抓包确认校验和字节位置。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每秒打印一组 `pm25_x10=` / `pm10_x10=`；帧损坏时打印 `bad frame`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 恒 `bad frame` | 校验和比较错位：代码比 `f[7]` 而非 `f[8]` | 按实际帧确认校验和字节位置 |
| 偶发丢一帧 | 打印阻塞约 23 ms，期间新帧覆盖 `frame` | 改用双缓冲或帧队列 |
| 提高波特率后无输出 | 传感器仍为 9600，采样错位 | 保持 MCU 与传感器同为 9600 |
| 某字节后接收停止 | 某回调分支漏掉重新武装 | 确认每个分支都调用 `HAL_UART_Receive_IT` |
| 帧头丢失后仍收满帧 | 索引大于 0 时不做同步判断 | 靠帧头与校验兜底，或改用状态机重同步 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证 9600 帧时序、打印阻塞与校验和字节位置。

## 深度文档（Round 52）

### 原理

本页讲帧字段语义与单位换算。`SDS011_FRAME_LEN`
为 10，帧布局为 `AA C0 pm25_lo pm25_hi pm10_lo
pm10_hi 00 00 checksum EB`。`process_frame` 按
小端拼回浓度：`pm25_x10 = (frame[3] << 8) |
frame[2]`，`pm10_x10 = (frame[5] << 8) | frame[4]`，
低字节在前。`pm25_x10` 与 `pm10_x10` 的单位是
0.1 µg/m³，打印值除以 10 才是 µg/m³：`125`
对应 12.5 µg/m³。`print_u16` 只打印整数，不
带小数点，换算在读取侧完成。帧中字节 6、7
为保留字节，注释布局写为 `00 00`。

校验和按 `frame_checksum_ok` 实现：把 `f[1]` 到
`f[6]` 累加进 `uint8_t`，自然按 256 取模，再与
`f[7]` 比较。求和范围包含命令字节 `0xC0` 与
两个浓度字段及保留字节 `f[6]`，不包含帧头
`f[0]` 与校验和自身。注意代码的比较对象是
`f[7]`，而帧布局注释把校验和画在 `f[8]`；
`f[8]` 在代码中从不被读取。按注释布局发送的
帧除非求和恰好为 0 否则会被判为 `bad frame`。

`HAL_UART_RxCpltCallback` 逐字节重武装接收，
`frame_index == 0U` 时收到非 `0xAA` 字节直接丢
弃并重新对齐；集满 10 字节才置 `frame_ready`。
`process_frame` 的拒绝路径集中在一处：帧头
`frame[0] != 0xAA`、命令 `frame[1] != 0xC0`、
帧尾 `frame[9] != 0xEB` 或校验和不通过，统一
打印 `bad frame`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，9600 8N1，中断接收 |
| 器件 | SDS011 | 10 字节数据帧，`AA C0 ... EB` |
| 帧长 | `SDS011_FRAME_LEN` | 10 字节，约 10.4 ms |
| 主循环 | 轮询周期 | `HAL_Delay(10)` |

### 关键参数与调优

- 浓度字段小端低字节先到。把 `frame[2]` 与
  `frame[3]` 顺序写反时，数值会放大 256 倍。
- 打印单位为 0.1 µg/m³。界面显示 µg/m³ 时
  除以 10 并保留一位小数，不要直接显示整数。
- 校验和求和为 `f[1]` 到 `f[6]`，比较对象为
  `f[7]`。改校验规则前先抓包确认实际校验和
  字节位置，不要只按注释布局判断。
- 帧头同步只在 `frame_index == 0U` 时生效。
  丢一字节后仍会集满 10 字节，靠帧头、命令、
  帧尾与校验和兜底拒绝。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每秒打印一组
`pm25_x10=` / `pm10_x10=`；帧损坏时打印
`bad frame`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 浓度数值放大 256 倍 | 低高字节拼错，`frame[2]` 应为低字节 | 按小端 `<< 8` 拼高字节 |
| 浓度显示差 10 倍 | 把 `pm25_x10` 当 µg/m³ 直接显示 | 显示前除以 10 |
| 恒 `bad frame` | 校验和比较对象 `f[7]` 与注释布局 `f[8]` 不一致 | 按实际帧确认校验和字节位置 |
| 命令或帧尾错误被打印数据 | `process_frame` 未通过帧头 / 命令 / 帧尾检查 | 确认 `frame[1] == 0xC0` 且 `frame[9] == 0xEB` |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证浓度字段小端顺序、0.1 µg/m³ 单位与校验和字节位置。

## 深度文档（Round 53）

### 原理

本页讲帧同步状态机的状态转移。接收以
`HAL_UART_Receive_IT` 每次收 1 字节运行，
`HAL_UART_RxCpltCallback` 是状态机本体。
状态由 `frame_index` 表达：`frame_index ==
0U` 时只接受 `0xAA`，其他字节直接丢弃并
重新武装单字节接收，状态保持在 0；收到
`0xAA` 时写入 `frame[0]`，`frame_index`
变为 1。`frame_index > 0` 时不再做任何
筛选，收到的字节无条件写入
`frame[frame_index]` 并递增。集满
`SDS011_FRAME_LEN` 即 10 字节后，
`frame_index` 复位为 0 并置 `frame_ready = 1U`，
下一帧从同步状态重新开始。

主循环以 `HAL_Delay(10)` 轮询 `frame_ready`，
置 0 后调用 `process_frame`。`process_frame`
在集帧之后做第二道校验：`frame[0]` 必须为
`0xAA`，`frame[1]` 必须为命令 `0xC0`，
`frame[9]` 必须为帧尾 `0xEB`，且
`frame_checksum_ok` 通过，否则打印
`bad frame`。帧布局为 `AA C0 pm25_lo pm25_hi
pm10_lo pm10_hi 00 00 checksum EB`：浓度字段
小端，`pm25` 取 `frame[2]` 与 `frame[3]`，
`pm10` 取 `frame[4]` 与 `frame[5]`；字节 6、7
为保留字节，布局注释中记为 `00 00`。同步
只在帧首生效，中途丢一字节时状态机仍会
集满 10 字节，靠 `process_frame` 的头、命令、
尾与校验和拒绝。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，9600 8N1，中断接收 |
| 器件 | SDS011 | 10 字节数据帧，`AA C0 ... EB` |
| 同步字节 | `frame[0]` | `0xAA`，仅 `frame_index == 0U` 时检查 |
| 帧长 | `SDS011_FRAME_LEN` | 10 字节，`frame_ready` 在集满时置位 |

### 关键参数与调优

- `frame_index == 0U` 的丢弃分支每次都重新
  武装 `HAL_UART_Receive_IT`。漏掉重武装会
  让接收在第一个非 `0xAA` 字节后停摆。
- `frame_index > 0` 无条件收集中途的
  `0xAA` 也会被当作数据字节。不要在中间
  状态加入帧头判断，否则帧长计数错乱。
- 主循环轮询周期 10 ms 与 9600 8N1 下
  10 字节帧约 10.4 ms 的间隔接近。帧处理
  滞后时，下一帧可能在 `frame_ready` 消费
  前覆盖 `frame` 缓冲。
- 保留字节 6、7 参与校验和求和范围。
  器件固件若在保留字节写入非零值，
  校验和会随之变化，`process_frame` 的
  校验必须按实际帧抓包确认。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每秒打印一组
`pm25_x10=` / `pm10_x10=`；帧损坏时打印
`bad frame`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 恒无输出，`frame_ready` 不置位 | 同步状态未收到 `0xAA`，或重武装缺失 | 确认丢弃分支后重新调用 `HAL_UART_Receive_IT` |
| 偶发 `bad frame` 后恢复 | 中途丢字节，集满 10 字节但头 / 命令 / 尾错位 | 靠 `process_frame` 拒绝，等待下一帧重新同步 |
| 数据错位但无 `bad frame` | 中间状态把 `0xAA` 当数据收进，校验和恰好通过 | 检查波特率与接收重武装是否连续 |
| 浓度字段整体放大 256 倍 | 低高字节拼反，`frame[2]` 应为低字节 | 按小端 `(frame[3] << 8) \| frame[2]` 拼接 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证帧同步丢弃与重武装、中间状态无条件收集中断丢字节后的拒绝行为。

## 深度文档（Round 54）

### 原理

本页讲回调重武装纪律与 `frame_ready` 标志。
`uart_init` 末尾以 `HAL_UART_Receive_IT` 武装
一次 1 字节接收，目标是 `rx_byte`。此后每次
`HAL_UART_RxCpltCallback` 都重新武装，包括
丢弃路径：`frame_index == 0U` 且 `rx_byte`
不为 `0xAA` 时，先重武装再 `return`，不写入
`frame`，不递增 `frame_index`。正常路径把
字节写入 `frame[frame_index]` 并递增，集满
`SDS011_FRAME_LEN` 即 10 字节后把
`frame_index` 复位为 0、置 `frame_ready = 1U`，
再重武装。唯一不重武装的返回是
`uart->Instance != USART1` 的守卫，该回调不
属于本外设。

`frame_ready` 是普通 `uint8_t`，非 `volatile`；
`frame_index` 与 `frame` 同样是非易失的普通
变量，只有 `rx_byte` 是 `volatile uint8_t`。
主循环以 `HAL_Delay(10)` 轮询 `frame_ready`，
置 0 后调用 `process_frame`。9600 8N1 下 10
字节帧约需 10.4 ms，轮询间隔与帧间隔接近。
若一帧在主循环消费前又集满一帧，`frame`
会被新帧覆盖，`frame_ready` 仍只保持 1，
中间帧无计数丢失。

`process_frame` 在集帧后做校验：`frame[0]`
须为 `0xAA`，`frame[1]` 须为 `0xC0`，
`frame[9]` 须为 `0xEB`，且 `frame_checksum_ok`
通过。校验和把 `frame[1]` 到 `frame[6]` 求和
与 `frame[7]` 比较，`frame[8]` 不参与校验。
任一条件不满足即打印 `bad frame` 并返回，
`frame_ready` 已在主循环中清 0，下一帧从
同步状态重新开始。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，9600 8N1，中断接收 |
| 器件 | SDS011 | 10 字节帧，`AA C0 ... EB` |
| 接收 | `HAL_UART_Receive_IT` | 每次 1 字节，回调内重武装 |
| 标志 | `frame_ready` | 普通 `uint8_t`，集满 10 字节置 1 |

### 关键参数与调优

- 每条回调路径都要重武装，含丢弃路径。漏掉
  丢弃分支的重武装会让接收停在第一个非
  `0xAA` 字节，之后再无中断。
- `frame_ready` 与 `frame_index` 应改为
  `volatile`。当前代码靠 `HAL_Delay` 的函数
  调用迫使主循环重新读内存，优化级别提高后
  该假设不再可靠。
- 轮询间隔 10 ms 与帧间隔 10.4 ms 接近。
  需要可靠消费时把轮询改为标志中断，或用
  双缓冲保存集满的帧。
- `frame[8]` 不参与任何校验。帧布局若把
  保留字节定义为固定值，应在 `process_frame`
  中补上检查。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每秒打印一组
`pm25_x10=` / `pm10_x10=`；帧损坏时打印
`bad frame`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 收到首个非 `0xAA` 后接收停摆 | 丢弃路径漏掉 `HAL_UART_Receive_IT` 重武装 | 在丢弃分支重武装后再返回 |
| `frame_ready` 置位后主循环不响应 | 非 `volatile` 标志被编译器缓存旧值 | 把 `frame_ready` 与 `frame_index` 改为 `volatile` |
| 偶发 `bad frame` 伴随数据跳变 | 轮询滞后，新帧覆盖未消费的 `frame` | 缩短轮询间隔或改双缓冲集帧 |
| 坏帧后永久无输出 | `frame_index` 未在集满时复位 | 集满 10 字节后把 `frame_index` 置 0 再重武装 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证回调每路径重武装、非 `volatile` 的 `frame_ready` 轮询与帧覆盖的硬件行为。

## 深度文档（Round 55）

### 原理

本页讲 `print_u16` 的手工格式化与浓度
单位。代码没有使用 `printf`，`print_u16`
以 `char buf[6]` 逐位组装：依次取
`v / 10000U % 10U`、`v / 1000U % 10U`、
`v / 100U % 10U`、`v / 10U % 10U` 与
`v % 10U`，每位加上 `'0'`，末尾补
`'\n'`，最后以 6 字节阻塞发送。输出
固定为 5 位零填充整数，`0` 打印为
`00000`，`850` 打印为 `00850`。文件里
只有这一个打印函数，没有处理符号的
变体：`pm25_x10` 与 `pm10_x10` 都是
`uint16_t`，由帧字节按小端拼成，符号
概念不在协议字段里。把有符号量传给
`print_u16` 只会打印其无符号位模式，
例如 `-1` 的位模式显示为 `65535`。

`process_frame` 从 10 字节帧
`AA C0 ... EB` 取字段：
`pm25_x10 = (uint16_t)((uint16_t)frame[3]
<< 8 | frame[2])`，`pm10_x10` 同理取
`frame[5]` 与 `frame[4]`。字段单位为
`0.1 ug/m3`，打印值除以 10 才得到
`ug/m3`，例如 `00850` 对应 85.0
`ug/m3`。打印只在帧头 `0xAA`、帧类型
`0xC0`、帧尾 `0xEB` 与校验和全部通过
后发生，`frame_ready` 在回调集满 10
字节时置 1，主循环以 10 ms 轮询消费。
`frame_ready` 是普通 `uint8_t`，非
`volatile`，`frame` 与 `frame_index`
同样非易失，只有 `rx_byte` 是
`volatile`。传感器上报 0 时，两个字段
都是 `0x0000`，校验和通过后照常打印
`pm25_x10=00000` 与 `pm10_x10=00000`，
代码没有阈值或合理性检查，零浓度与
传感器故障在输出上完全相同。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，9600 8N1，中断接收 |
| 器件 | SDS011 | 10 字节帧 `AA C0 ... EB`，`SDS011_FRAME_LEN` 为 10 |
| 字段 | `pm25_x10` / `pm10_x10` | 小端 `uint16_t`，单位 `0.1 ug/m3` |
| 打印 | `print_u16` | 5 位零填充加换行，6 字节阻塞发送，无 `printf` |
| 标志 | `frame_ready` | 普通 `uint8_t`，集满 10 字节置 1 |

### 关键参数与调优

- 保持 5 位零填充的宽度。固定宽度让
  终端逐行对齐，`00000` 与 `00850`
  的位数相同，解析时无需处理可变
  长度。改成无前导零的打印会让小
  浓度行的列位置漂移。
- 解释打印值时除以 10。`pm25_x10`
  与 `pm10_x10` 的字段名与单位都
  是 `0.1 ug/m3`，直接当作 `ug/m3`
  读数会高估 10 倍。
- `frame_ready` 与 `frame_index` 改为
  `volatile` 后，回调置位与主循环轮询
  的可见性不再依赖 `HAL_Delay` 调用。
- 零值需要区分时，在 `process_frame`
  里补阈值判断。当前只做帧头、帧尾
  与校验和三项检查，零字段的帧与
  正常帧走同一打印路径。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每秒打印一组
`pm25_x10=` / `pm10_x10=`，值域为 5 位
零填充整数；帧损坏时打印 `bad frame`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 读数高估 10 倍 | 把 `pm25_x10` 的 `0.1 ug/m3` 值直接当作 `ug/m3` | 解释时除以 10 |
| 小浓度行缺少前导零 | `print_u16` 改为按数值长度打印 | 恢复 5 位固定宽度组装 |
| 打印出 `65535` 却无负号 | 有符号量传入 `print_u16`，位模式被当作无符号 | 保持字段为 `uint16_t`，或补符号打印函数 |
| 传感器上报 0 仍打印 `00000` | 零字段帧校验通过，代码无阈值检查 | 在 `process_frame` 里补零值或合理性判断 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证 `print_u16` 零填充打印、`0.1 ug/m3` 字段除以 10 换算与零值帧照常打印的硬件行为。

## 深度文档（Round 56）

### 原理

本页讲 `frame_checksum_ok` 的确切
定义。函数以 `uint8_t sum = 0U` 起
始，循环 `i = 1U; i < 7U; i++` 把
`f[1]` 至 `f[6]` 逐个累加，每次
都写回 `uint8_t`，即按模 256 截断；
最后返回 `sum == f[7]`。也就是说，
累加范围是索引 1 到 6，比较对象
是索引 7。索引 6 的保留字节计入
累加，索引 7 在代码里承担校验
字节的角色，索引 8 不参与校验。
注释把帧写成 `AA C0 pm25_lo pm25_hi
pm10_lo pm10_hi 00 00 checksum EB`，
与代码的索引分工并不一致：按注释
布局，校验字节应在索引 8，而代码
比较的是索引 7。

`process_frame` 先做四项检查：
`frame[0] == 0xAA`、`frame[1] == 0xC0`、
`frame[9] == 0xEB` 且
`frame_checksum_ok(frame)` 为真，
任一不满足就打印 `bad frame` 并
返回。通过后按小端解码：
`pm25_x10 = (uint16_t)((uint16_t)frame[3]
<< 8 | frame[2])`，`pm10_x10` 同理
取 `frame[5]` 与 `frame[4]`，再用
唯一的 `print_u16` 打印。本文件
没有处理符号的打印函数，两个浓度
字段都是 `uint16_t`，单位为
`0.1 ug/m3`。坏帧的四条路径在
打印前汇合，终端只看到一行
`bad frame`，无法区分是哪一项失败。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，9600 8N1，中断接收，优先级 2 |
| 器件 | SDS011 | 10 字节帧 `AA C0 ... EB`，`SDS011_FRAME_LEN` 为 10 |
| 校验 | `frame_checksum_ok` | 索引 1 至 6 的 `uint8_t` 累加，与索引 7 比较 |
| 字段 | `pm25_x10` / `pm10_x10` | 小端 `uint16_t`，单位 `0.1 ug/m3` |
| 打印 | `print_u16` | 5 位零填充加换行，6 字节阻塞发送 |

### 关键参数与调优

- 保持累加写回 `uint8_t`。改用
  更宽的累加器再比较会让溢出帧
  的判定改变，模 256 截断是当前
  校验定义的一部分。
- 校验范围固定为索引 1 至 6。
  把循环上界改成 8 会把索引 7
  也算进累加，比较对象若仍是
  索引 7，校验条件会退化为恒等
  式，坏帧全部放行。
- 帧头、命令、帧尾与校验和在
  同一条件里短路。需要定位坏帧
  原因时，分项打印各检查结果，
  不要只靠 `bad frame` 一行。
- 解码保持小端：低字节在前，
  高字节左移 8 位。交换
  `frame[2]` 与 `frame[3]` 会让
  浓度放大或缩小 256 倍。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每秒打印一组
`pm25_x10=` / `pm10_x10=`，值域为 5 位
零填充整数；帧损坏时打印 `bad frame`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 合法帧被判 `bad frame` | 校验按索引 1 至 6 累加并与索引 7 比较，发送端把校验放在索引 8 | 对齐发送端校验位置，或把比较对象改为索引 8 并把累加扩到索引 7 |
| 索引 8 被改动后仍正常打印 | `process_frame` 不检查索引 8，改动不影响任何判定 | 把索引 8 纳入校验或明确忽略它的约定 |
| 浓度值放大 256 倍 | 解码时高低字节颠倒，`frame[3]` 与 `frame[2]` 左右互换 | 恢复低字节在前、高字节左移 8 位的拼法 |
| 坏帧只显示 `bad frame` | 四项检查短路在同一条件里，失败项不被区分 | 分项检查帧头、命令、帧尾与校验和并分别打印 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证索引 1 至 6 的 `uint8_t` 累加与索引 7 的比较、索引 8 被忽略、以及四项检查短路后只打印 `bad frame` 的硬件行为。

## 深度文档（Round 58）

### 原理

本页讲帧校验的检查顺序与浓度解码。`process_frame`先用一个`if` 依次检查`frame[0] != 0xAAU`、`frame[1] != 0xC0U`
、`frame[9] != 0xEBU`，最后才检查`!frame_checksum_ok(frame)`。任一条件成立就打印`bad frame`并返回，不做解码。
条件用`||`连接，短路求值使帧头、命令或帧尾不匹配时根本不调用校验函数，校验只在前三项都通过时执行。
`frame_checksum_ok`把索引`1U`到 `6U`的字节用 `uint8_t sum`累加，溢出按`uint8_t` 回绕，与索引 `7U`比较。索引
`8U` 不被任何检查读取，内容改动不影响判定。

帧布局注释为`AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB`，浓度是小端、单位`0.1 ug/m3`。
校验通过后解码为`pm25_x10 = (uint16_t)((uint16_t)frame[3] << 8 | frame[2])`与
`pm10_x10 = (uint16_t)((uint16_t)frame[5] << 8 | frame[4])`：低字节在前，高字节左移 8位再或上低字节。随后打印
`pm25_x10=` 与`pm10_x10=`，各跟一行`print_u16`。`print_u16`用除`10000U`、`1000U`、`100U`、`10U`与取模逐位写出
5 个零填充数字，再加换行，共发 6 字节，例如值 50打印为`00050`。

帧组装在`HAL_UART_RxCpltCallback`里逐字节进行。首字节 `frame_index ==0U`时若 `rx_byte !=0xAAU`
直接重武装接收并丢弃；否则写入`frame[frame_index]`，`frame_index++`，满`SDS011_FRAME_LEN`即`10U`时归零并置
`frame_ready`。主循环看到`frame_ready`先清零再调`process_frame`，坏帧路径只打印一行，下一帧继续组装。例如帧
`AA C0 32 00 64 00 00 56 00 EB`的校验和为索引1 至 6的和 `0x56`，解码为`pm25_x10=00050`与 `pm10_x10=00100`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | AF7_USART1，推挽，高速，9600 8N1 |
| PA10 | USART1 RX | AF7_USART1，推挽，高速，9600 8N1 |
| USART1 IRQ | 单字节接收 | 优先级 2，`HAL_UART_Receive_IT`，长度 1 |

### 关键参数与调优

- 校验范围固定为索引 `1U` 至 `6U`，比较对象是索引`7U`。把上界改到`7U`会让索引 7同时参与累加与比较，校验退化。
- 索引 `8U` 被完全忽略。发送端改动该字节时打印不变，不代表帧内容无变化。
- 解码保持小端：`frame[2]` 与`frame[4]` 是低字节，`frame[3]` 与`frame[5]`左移8 位。
  交换高低字节会让浓度放大或缩小256 倍。
- `print_u16` 输出固定 5 位零填充。值域为 `uint16_t`，最大`65535`，5位足够，不会截断。
- 坏帧只打印`bad frame`一行，失败项不被区分。定位原因时分项检查帧头、命令、帧尾与校验和。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每帧打印一组 5 位零填充的 `pm25_x10=`/`pm10_x10=`；帧损坏时打印`bad frame`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 合法帧被判 `bad frame` | 帧头、命令或帧尾不匹配，短路在校验前返回 | 先核对 `frame[0]`、`frame[1]`、`frame[9]` |
| 校验和正确却判坏帧 | 累加范围被改到索引 7，索引 7 参与了自身比较 | 恢复索引 `1U` 至 `6U` 累加、与索引 `7U` 比较 |
| 索引 8 被改动后仍正常打印 | `process_frame` 不检查索引 8 | 把索引 8 纳入校验或明确忽略它的约定 |
| 浓度值放大 256 倍 | 解码时高低字节颠倒，`frame[3]` 与 `frame[2]` 互换 | 恢复低字节在前、高字节左移 8 位的拼法 |
| 打印值少于 5 位 | `print_u16` 的零填充被改成按数值长度输出 | 恢复按 `10000U` 至 `1U` 逐位写出 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证帧头`0xAA`、命令`0xC0`、帧尾 `0xEB` 与索引 1 至6
校验和的检查顺序、小端解码`frame[3] << 8 | frame[2]` 与 `frame[5] << 8 | frame[4]`、以及坏帧只打印`bad frame`
的硬件行为。

## 深度文档（Round 60）

### 原理

本页讲中断组装与主循环解析的分离。`uart_init` 以 9600 8N1 配置
USART1，启用 `USART1_IRQn` 优先级 2，并以 `HAL_UART_Receive_IT`
武装单字节接收，目标是 `rx_byte`。`HAL_UART_RxCpltCallback` 在中断
里逐字节组装帧：`frame_index == 0U` 且 `rx_byte != 0xAAU` 时丢弃该
字节并重新武装；否则写入 `frame[frame_index]`，`frame_index++`，
满 `SDS011_FRAME_LEN` 即 `10U` 时归零并置 `frame_ready = 1U`。每条
路径末尾都重新武装一次单字节接收。

解析不在中断里做。主循环每次 `HAL_Delay(10)` 轮询 `frame_ready`，
置位后先清零再调 `process_frame`。`process_frame` 检查帧头 `0xAA`、
命令 `0xC0`、帧尾 `0xEB` 与校验和，任一不匹配只打印 `bad frame`；
通过后解码 `pm25_x10 = (uint16_t)((uint16_t)frame[3] << 8 | frame[2])`
与 `pm10_x10 = (uint16_t)((uint16_t)frame[5] << 8 | frame[4])`，
各打印一行 5 位零填充数字。打印走阻塞 `HAL_UART_Transmit`，与接收
共用同一 USART1：中断继续收字节，主循环在发送期间不解析。

`rx_byte` 是 `volatile uint8_t`，而 `frame`、`frame_index` 与
`frame_ready` 都是普通变量。`frame_ready` 的置位在中断里，读取在
主循环里，`volatile` 只加在 `rx_byte` 上。`process_frame` 读到的
`frame` 是中断组装完后的一整帧，中间不会被新帧覆盖，因为
`frame_index` 归零后新帧从 `frame[0]` 重新写起。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | AF7_USART1，推挽，高速，9600 8N1 |
| PA10 | USART1 RX | AF7_USART1，推挽，高速，9600 8N1 |
| USART1 IRQ | 单字节接收 | 优先级 2，`HAL_UART_Receive_IT`，长度 1 |
| 器件 | SDS011 | 10 字节帧，`SDS011_FRAME_LEN` 为 `10U` |

### 关键参数与调优

- 波特率 9600。10 字节帧约 10.4 ms，与主循环 `HAL_Delay(10)` 的
  轮询周期几乎相等，`frame_ready` 最多滞后一个轮询周期。
- 接收长度固定为 1 字节。`HAL_UART_Receive_IT` 每次只收一个字节，
  丢弃非 `0xAA` 首字节后立即重新武装，不等整帧。
- `frame_ready` 置位后主循环先清零再解析。清零顺序颠倒会让同一帧
  被重复解析。
- 浓度单位是 `0.1 ug/m3`，`print_u16` 固定输出 5 位零填充，值域
  `uint16_t` 最大 `65535`，5 位足够。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每帧打印一组 5 位零填充的 `pm25_x10=`
与 `pm10_x10=`；帧损坏时打印 `bad frame`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 帧组装后主循环不解析 | `frame_ready` 未置位，`frame_index` 未满 10 | 核对满帧时归零与置位，确认首字节为 `0xAA` |
| 同一帧被打印两次 | 主循环解析前未清零 `frame_ready` | 保持先清零再调 `process_frame` |
| 丢字节后帧错位 | 某条回调路径漏了重新武装 `HAL_UART_Receive_IT` | 每条路径末尾都重新武装单字节接收 |
| 合法帧被判 `bad frame` | 帧头、命令或帧尾不匹配，短路在校验前返回 | 先核对 `frame[0]`、`frame[1]`、`frame[9]` |
| 浓度值放大 256 倍 | 解码时高低字节颠倒，`frame[3]` 与 `frame[2]` 互换 | 恢复低字节在前、高字节左移 8 位的拼法 |

构建 VERIFIED（Round 41）。硬件行为 INCONCLUSIVE：未烧录、未连接
真实 SDS011 验证中断逐字节组装与主循环解析的分离、`frame_ready`
非 `volatile` 的读取行为、以及打印与接收共用 USART1 时的硬件行为。

## 深度文档（Round 61）

### 原理

本页讲接收武装的返回值与错误回调缺失。`uart_init` 在 `main.c`
里先配 PA9 与 PA10 为 AF7_USART1，再以 9600 8N1 调
`HAL_UART_Init`，随后使能 `USART1_IRQn` 优先级 2，并以
`HAL_UART_Receive_IT(&uart_handle, (uint8_t *)&rx_byte, 1U)` 武装
第一个字节。`HAL_UART_RxCpltCallback` 的每条路径末尾都重新调
`HAL_UART_Receive_IT` 收下一个字节，包括首字节不是 `0xAA` 的
丢弃路径。所有 `HAL_UART_Receive_IT` 的返回值都不检查，
代码里也没有 `HAL_UART_ErrorCallback`。

一旦某次重新武装失败，接收就停止，`frame_index` 不再推进，
主循环的 `HAL_Delay(10)` 轮询只会看到 `frame_ready` 保持 0，
串口不再有任何新帧。`uart_init` 里的武装发生在 `main` 打印
`sds011 ready` 之前，首字节接收在横幅发出前就已就绪。
`process_frame` 的阻塞打印走同一 USART1，发送期间中断仍可
收字节，`frame` 与 `frame_index` 由中断侧独占写入。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `uart_init` 配 AF7_USART1，推挽，高速，9600 8N1 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| USART1 IRQ | 单字节接收 | `uart_init` 内使能，优先级 2，`HAL_UART_Receive_IT` 长度 1 |
| 器件 | SDS011 | 10 字节帧，`SDS011_FRAME_LEN` 为 `10U` |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟；`HAL_UART_MspInit` 只使能 `USART1` 时钟 |

### 关键参数与调优

- 波特率 9600。10 字节帧约 10.4 ms，与主循环 `HAL_Delay(10)`
  的轮询周期几乎相等，`frame_ready` 最多滞后一个轮询周期。
- 接收长度固定为 1 字节。丢弃非 `0xAA` 首字节后立即重新武装，
  不等整帧；任何路径漏掉重新武装都会停住后续接收。
- `frame_ready` 置位后主循环先清零再调 `process_frame`。
  清零顺序颠倒会让同一帧被重复解析。
- 浓度单位是 `0.1 ug/m3`，`print_u16` 固定输出 5 位零填充，
  值域 `uint16_t` 最大 `65535`，5 位足够。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每帧打印一组 5 位零填充的 `pm25_x10=`
与 `pm10_x10=`；帧损坏时打印 `bad frame`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 收到几帧后不再有输出 | 某次 `HAL_UART_Receive_IT` 重新武装失败，返回值未检查 | 检查武装返回值并补上错误回调 |
| 丢字节后帧错位 | 某条回调路径漏了重新武装单字节接收 | 每条路径末尾都重新武装 |
| 首字节同步后仍频繁 `bad frame` | 帧头、命令或帧尾不匹配，短路在校验前返回 | 先核对 `frame[0]`、`frame[1]`、`frame[9]` |
| 同一帧被打印两次 | 主循环解析前未清零 `frame_ready` | 保持先清零再调 `process_frame` |
| 浓度值放大 256 倍 | 解码时高低字节颠倒，`frame[3]` 与 `frame[2]` 互换 | 恢复低字节在前、高字节左移 8 位的拼法 |

构建 VERIFIED（Round 41）。硬件行为 INCONCLUSIVE：未烧录、未连接
真实 SDS011 验证 `uart_init` 内首字节武装先于 `sds011 ready`
打印的硬件行为、重新武装返回值未检查时接收停止的表现、
以及打印与接收共用 USART1 时的硬件行为。

## 深度文档（Round 62）

### 原理

本页讲帧字段布局与校验和的实际作用范围。代码按下标处理 10 字节帧：
`frame[0]` 为 `0xAA`，`frame[1]` 为 `0xC0`，`frame[2]` 与 `frame[3]`
是 PM2.5 的低高字节，`frame[4]` 与 `frame[5]` 是 PM10 的低高字节，
`frame[6]` 为保留字节，`frame[7]` 是校验比较字节，`frame[9]` 为
`0xEB`。`frame_checksum_ok` 只累加 `f[1]` 至 `f[6]` 共 6 个字节，
以 `uint8_t` 自然回绕，与 `f[7]` 比较；`frame[8]` 在整个解析路径
中从不被读取。`process_frame` 的判定是左到右短路的 `||` 链：
先查 `frame[0]`，再查 `frame[1]`，再查 `frame[9]`，最后才求校验和，
任一前项失败都直接打印 `bad frame` 而不计算校验和。浓度解码为
`frame[2] | frame[3] << 8` 与 `frame[4] | frame[5] << 8`，
`print_u16` 固定输出 5 位零填充数字加换行。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `uart_init` 配 AF7_USART1，推挽，高速，9600 8N1 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| USART1 IRQ | 单字节接收 | `uart_init` 内使能，优先级 2，`HAL_UART_Receive_IT` 长度 1 |
| 器件 | SDS011 | 10 字节帧，`SDS011_FRAME_LEN` 为 `10U` |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟；`HAL_UART_MspInit` 只使能 `USART1` 时钟 |

### 关键参数与调优

- 校验和只覆盖 `f[1]` 至 `f[6]`，`f[7]` 是比较字节，`f[8]` 不参与
  任何判定；改动累加上限 `i < 7U` 会改变校验基准。
- 累加用 `uint8_t sum`，超过 255 时自然回绕，校验本质是模 256 求和。
- 波特率 9600，接收长度固定 1 字节，`frame_index` 满 10 后归零并
  置 `frame_ready`；主循环 `HAL_Delay(10)` 轮询解析。
- 浓度单位是 `0.1 ug/m3`，`uint16_t` 最大 `65535`，`print_u16`
  的 5 位零填充足够覆盖。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每帧打印一组 5 位零填充的 `pm25_x10=`
与 `pm10_x10=`；帧损坏时打印 `bad frame`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 合法帧全部判 `bad frame` | 校验比较字节在 `frame[7]`，与器件实际校验位置不符 | 核对 `frame_checksum_ok` 的比较下标与累加范围 |
| `frame[8]` 损坏仍被接受 | `frame[8]` 从不被读取或校验 | 确认是否需要把 `frame[8]` 纳入判定 |
| 坏帧不显示校验信息 | 短路 `||` 链在帧头、命令或帧尾处已返回 | 保持短路顺序，先核对 `frame[0]`、`frame[1]`、`frame[9]` |
| 浓度值放大 256 倍 | 解码时高低字节颠倒，`frame[3]` 与 `frame[2]` 互换 | 恢复低字节在前、高字节左移 8 位的拼法 |

构建 VERIFIED（Round 41）。硬件行为 INCONCLUSIVE：未烧录、未连接
真实 SDS011 验证校验和只覆盖 `f[1]` 至 `f[6]` 并与 `f[7]` 比较的
硬件行为、`frame[8]` 从不被读取的影响、以及短路判定下 `bad frame`
的实际触发条件。

## 深度文档（Round 63）

### 原理

本页讲帧同步只在首字节与组装、解析共享同一块缓冲。`HAL_UART_RxCpltCallback`
在 `frame_index == 0U` 且 `rx_byte != 0xAAU` 时丢弃该字节并立即重新
武装；一旦 `0xAA` 被接受，后续 9 个字节按 `frame[frame_index] = rx_byte`
无条件存入，帧内不再检查帧头、命令或帧尾，`frame_index` 满
`SDS011_FRAME_LEN`（10）后归零并置 `frame_ready`，每条路径末尾都重新
武装单字节接收。`frame` 只由中断侧写入，主循环在 `frame_ready` 置位后
先清零再调 `process_frame`，但 `process_frame` 读 `frame[0]` 至
`frame[9]` 时中断仍可收下一帧并从 `frame[0]` 开始覆盖，没有拷贝
或锁保护。9600 波特率下 10 字节约 10.4 毫秒，与主循环
`HAL_Delay(10)` 的轮询周期几乎相等，解析期间下一帧已可能写回
`frame` 的前几个字节。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `uart_init` 配 AF7_USART1，推挽，高速，9600 8N1 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| USART1 IRQ | 单字节接收 | `uart_init` 内使能，优先级 2，`HAL_UART_Receive_IT` 长度 1 |
| 器件 | SDS011 | 10 字节帧，`SDS011_FRAME_LEN` 为 `10U` |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟；`HAL_UART_MspInit` 只使能 `USART1` 时钟 |

### 关键参数与调优

- 同步只发生在 `frame_index == 0U` 的首字节，帧内字节不校验
  位置；丢同步后要等下一个 `0xAA` 出现在 `frame_index` 为 0
  的位置才重新对齐。
- `frame` 与 `frame_index` 由中断独占写入，`process_frame` 在
  主循环读同一数组，没有中间拷贝；解析与下一帧组装可重叠。
- 帧长 10 字节、波特率 9600，帧间隔约 10.4 毫秒，主循环
  `HAL_Delay(10)` 的轮询粒度与帧间隔同量级。
- `rx_byte` 是单个 `volatile uint8_t`，每次回调只处理一个字节，
  重新武装发生在每条路径末尾。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每帧打印一组 5 位零填充的 `pm25_x10=`
与 `pm10_x10=`；帧损坏时打印 `bad frame`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 偶发 `bad frame` 但器件正常 | 解析期间下一帧已覆盖 `frame` 前几字节 | 需要时在解析前把 `frame` 拷到主循环本地数组 |
| 丢同步后长时间无帧 | 帧内不再对齐，只能等 `frame_index` 为 0 时的 `0xAA` | 保持首字节丢弃与重新武装，确认丢字节位置 |
| 浓度偶发跳变 | `process_frame` 读到新旧帧混合的 `frame` | 在解析前拷贝帧，或确认主循环轮询未滞后一帧 |
| 帧内字节错位仍被组装 | 帧内 9 字节无条件存入，不查帧尾 | 保持满 10 字节才置 `frame_ready`，由 `process_frame` 判定 |

构建 VERIFIED（Round 41）。
硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证首字节同步后帧内 9 字节无条件组装的硬件行为、解析期间下一帧覆盖 `frame` 的硬件行为、以及 9600 波特率下帧间隔约 10.4 毫秒与主循环 `HAL_Delay(10)` 的实际配合。

## 深度文档（Round 64）

### 原理

本页讲帧字段偏移、浓度组装与校验和。数据帧固定
10 字节：`f[0]` 为 `0xAA`、`f[1]` 为 `0xC0`、
`f[2]` 与 `f[3]` 是 PM2.5 的低字节与高字节、
`f[4]` 与 `f[5]` 是 PM10 的低字节与高字节、
`f[6]` 与 `f[8]` 为保留字节 `00`、`f[7]` 为校验和、
`f[9]` 为 `0xEB`。浓度按小端组装：`pm25_x10` 取
`(uint16_t)((uint16_t)frame[3] << 8 | frame[2])`，
`pm10_x10` 同理用 `frame[5]` 与 `frame[4]`；单位
是 0.1 微克每立方米，`print_u16` 固定输出 5 位
零填充加换行。

校验和 `frame_checksum_ok` 从 `i = 1U` 累加到
`i < 7U`，即把 `f[1]` 至 `f[6]` 加进 `uint8_t`
变量 `sum`，溢出按 256 取模，与 `f[7]` 比较。
`process_frame` 只检查 `f[0]`、`f[1]`、`f[9]` 与
校验和，保留字节 `f[6]` 与 `f[8]` 从不检查。
串口为 USART1、9600 8N1，接收中断逐字节存入
`frame`，主循环以 `HAL_Delay(10)` 轮询 `frame_ready`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `uart_init` 配 AF7_USART1，推挽，高速，9600 8N1 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 帧长 `SDS011_FRAME_LEN` 为 `10U`，满 10 字节才
  置 `frame_ready`；少一字节的帧不会进入解析。
- 校验和范围是 `f[1]` 至 `f[6]`，包含头字节
  `0xC0` 与保留字节 `f[6]`，不含帧头 `f[0]`、
  校验和本身与帧尾 `f[9]`。
- `sum` 是 `uint8_t`，超过 255 时自动回绕；把
  `sum` 改成 `uint16_t` 会让大浓度帧的校验失效。
- 保留字节 `f[6]` 与 `f[8]` 不做检查，任意值
  都能通过，只要校验和与帧头帧尾正确。
- 主循环轮询粒度 `HAL_Delay(10)`，9600 波特率
  下一帧约 10.4 毫秒，轮询节拍与帧间隔接近。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每帧打印一组 5 位零填充的
`pm25_x10=` 与 `pm10_x10=`；帧损坏时打印 `bad frame`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 浓度大小颠倒 | 组装时高低字节写反 | 恢复 `(frame[3] << 8) \| frame[2]` 的小端顺序 |
| 正常帧被判损坏 | 校验和累加范围被改 | 恢复 `i` 从 1 加到 6，含 `f[6]` |
| 校验和越界后误判 | `sum` 改成 `uint16_t` | 恢复 `uint8_t` 的回绕语义 |
| 保留字节异常仍输出 | `f[6]` 与 `f[8]` 从不检查 | 保持只查 `f[0]`、`f[1]`、`f[9]` 与校验和 |
| 浓度不足 5 位 | `print_u16` 改成按位长输出 | 恢复固定 5 位零填充 |

构建 VERIFIED（Round 41）。
硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证帧字段偏移与小端浓度组装的硬件行为、保留字节 `f[6]` 与 `f[8]` 不检查时校验和回绕的硬件行为、以及 9600 波特率下 10 毫秒轮询的硬件行为。

## 深度文档（Round 65）

### 原理

本页讲接收状态机的重同步与启动顺序。回调
`HAL_UART_RxCpltCallback` 的状态由 `frame_index`
决定：`frame_index == 0U` 且字节不是 `0xAA` 时
直接丢弃并重新武装，等待下一帧头；一旦进入
帧内，任何字节都按位置存入 `frame`，包括帧内
出现的 `0xAA`。存满 10 字节后 `frame_index`
复位为 0 并置 `frame_ready`，然后重新武装单
字节接收。`rx_byte` 是 `volatile`，`frame_index`
与 `frame_ready` 是普通静态变量，由中断写、
主循环读。`frame_ready` 为 1 时主循环清零并
调用 `process_frame`，其余时间以 `HAL_Delay(10)`
轮询。

`uart_init` 在使能 USART1 中断后就武装第一次
`HAL_UART_Receive_IT`，`main` 随后才打印
`sds011 ready`；启动期间到达的字节已经开始
收集。`process_frame` 只检查 `f[0]`、`f[1]`、
`f[9]` 与校验和，`f[6]` 与 `f[8]` 不检查。
校验和从 `i = 1U` 累加到 `i < 7U`，即 `f[1]`
至 `f[6]`，用 `uint8_t` 累加，超过 255 时回绕，
与 `f[7]` 比较。浓度组装为小端：PM2.5 取
`(frame[3] << 8) | frame[2]`，PM10 取
`(frame[5] << 8) | frame[4]`，单位 0.1 微克
每立方米。`bad frame` 只打印一行，不计数。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `uart_init` 配 AF7_USART1，推挽，高速，9600 8N1 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| USART1 中断 | 接收 | `uart_init` 中优先级 `(2U, 0U)` 并使能 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |

### 关键参数与调优

- 重同步只发生在 `frame_index == 0U`；帧内
  的 `0xAA` 按普通字节存入，不触发重同步。
- `SDS011_FRAME_LEN` 为 `10U`，满 10 字节才
  置 `frame_ready`；少一字节的帧不进入解析。
- 校验和范围 `f[1]` 至 `f[6]` 包含 `f[6]`，
  不含 `f[0]`、`f[7]` 与 `f[9]`。
- 浓度为 `uint16_t`，`print_u16` 固定输出
  5 位零填充加换行。
- 主循环轮询粒度 `HAL_Delay(10)`，与 9600
  波特率下一帧的间隔接近。

### 预期输出与故障排查

预期输出：`sds011 ready` 后每帧打印一组 5 位零填充的
`pm25_x10=` 与 `pm10_x10=`；帧损坏时打印 `bad frame`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 帧头前出现垃圾字节仍能收帧 | `frame_index == 0` 时非 `0xAA` 直接丢弃 | 保持只在帧首重同步 |
| 帧内 `0xAA` 后解析错位 | 帧内字节一律按位置存入 | 知晓重同步只在帧首生效 |
| 损坏帧只打印一行 | `bad frame` 不计数、不输出原因 | 属于演示范围，需要时补计数 |
| 正常帧被判损坏 | 校验和累加范围改动 | 恢复 `i` 从 1 加到 6，含 `f[6]` |
| 浓度不足 5 位 | `print_u16` 改成按位长输出 | 恢复固定 5 位零填充 |

构建 VERIFIED（Round 41）。
硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证帧首重同步与帧内 `0xAA` 按位置存入的硬件行为、`frame_index` 与 `frame_ready` 非 `volatile` 时主循环读取的硬件行为、以及启动期间字节收集的硬件行为。

## 深度文档（Round 66）

### 原理

本页讲帧布局、校验和的回绕与被动
监听的边界。数据帧固定 10 字节：

| 偏移 | 内容 | 说明 |
| --- | --- | --- |
| 0 | `0xAA` | 帧头 |
| 1 | `0xC0` | 数据帧类型 |
| 2-3 | PM2.5 | 小端，0.1 µg/m³ 单位 |
| 4-5 | PM10 | 小端，0.1 µg/m³ 单位 |
| 6 | `0x00` | 保留，校验和计算中计入 |
| 7 | 校验和 | `f[1]` 至 `f[6]` 的 `uint8_t` 求和 |
| 8 | `0x00` | 保留，`process_frame` 不检查 |
| 9 | `0xEB` | 帧尾 |

`frame_checksum_ok` 用 `uint8_t` 累加
`f[1]` 至 `f[6]`，超过 255 时回绕，
与 `f[7]` 比较。`process_frame` 只
检查 `f[0]`、`f[1]`、`f[9]` 与校验和，
`f[6]` 与 `f[8]` 不做内容校验。
`print_u16` 输出五位零补数字加换行，
浓度值除以 10 即 µg/m³。固件只监听
传感器自主上报的数据帧，不发送查询
命令；`uart_init` 武装单字节中断接收
后，回调按 `frame_index` 逐字节收集，
`frame_index == 0` 时非 `0xAA` 字节
直接丢弃重同步。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉；接 SDS011 RX |
| PA10 | USART1 RX | 同上，AF7_USART1；接 SDS011 TX |
| 串口 | 波特率 | 9600 8N1，无流控；NVIC 优先级 `(2U, 0U)` |
| 器件 | SDS011 | 激光粉尘传感器，数据帧 10 字节 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 波特率固定 9600 8N1；改动波特率
  时传感器端必须同步，否则帧头与
  校验和全部失效。
- 校验和用 `uint8_t` 累加并回绕，
  与 SDS011 协议一致；改用宽类型
  累加会拒绝合法帧。
- 主循环以 `HAL_Delay(10)` 轮询
  `frame_ready`；帧间隔约 1 秒时
  轮询延迟可忽略。
- 固件不发命令，传感器必须处于
  自主上报模式；需要查询模式时
  另行实现命令帧发送。

### 预期输出与故障排查

预期输出：`sds011 ready` 后，每帧打印
`pm25_x10=NNNNN` 与 `pm10_x10=NNNNN`
（除以 10 为 µg/m³），例如
`pm25_x10=00042` 表示 4.2 µg/m³；
损坏帧只打印 `bad frame`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 只有 `bad frame` | 波特率不符、TX/RX 接反或校验和计算不一致 | 确认 9600 8N1，PA9 接传感器 RX、PA10 接传感器 TX |
| 只有 `sds011 ready` | 传感器未上报或接线错误 | 确认传感器上电且处于自主上报模式，检查共地 |
| 浓度恒为 `00000` | 传感器在洁净空气中或帧字段取错 | 核对小端组装：低字节在前，PM2.5 取 `f[2]`、`f[3]` |
| 偶发 `bad frame` | 帧内丢字节或干扰 | 保持 10 字节帧的完整接收，检查总线干扰 |
| 串口无输出 | PA9 未接串口适配器 TX 或波特率不符 | 确认 9600 8N1 与共地，检查 `uart_init` 的 AF7 配置 |

构建 VERIFIED（Round 41）。
硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证 9600 8N1 下帧收集的硬件行为、校验和回绕路径的硬件行为、以及 `frame_index` 与 `frame_ready` 非 `volatile` 时主循环读取的硬件行为。

## 深度文档（Round 67）

### 原理

本页讲重同步只发生在
帧头、调试打印与传感
器共用一条链路。接收
回调先判 `frame_index == 0`：
非 `0xAA` 的字节直接
丢弃并重新武装单字节
中断接收。进入帧后
不再判帧头，`0xAA`
也可以作为数据字节
收进 `frame`。收集满
10 字节后 `frame_index`
归零并置 `frame_ready`，
主循环每 10 ms 轮询
一次处理。`rx_byte`
是 `volatile`，`frame`、
`frame_index` 与
`frame_ready` 不是。

`process_frame` 只检查
`f[0]`、`f[1]`、`f[9]` 与
校验和，`f[6]` 与 `f[8]`
不做内容校验。校验和
用 `uint8_t` 累加
`f[1]` 至 `f[6]`，超过
255 时回绕，与 `f[7]`
比较。浓度按小端组装：
`pm25_x10 = (f[3] << 8) | f[2]`，
`pm10_x10 = (f[5] << 8) | f[4]`，
单位 0.1 µg/m³。`print_u16`
输出五位零补数字加
换行。

调试打印与传感器共用
USART1：PA9 同时是
传感器的 RX 与调试
打印的 TX，PA10 同时
是传感器的 TX 与调试
接收的 RX。`uart_write`
用阻塞发送发
`sds011 ready` 与浓度
行，字节进入传感器
的 RX 线；串口终端
要看到打印，需在
PA9 上分接或与传感
器共线。固件不发送
查询命令，传感器须
处于自主上报模式；
`uart_init` 武装单
字节中断接收后，回调
逐字节收集。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉；接 SDS011 RX 与调试打印 |
| PA10 | USART1 RX | 同上，AF7_USART1；接 SDS011 TX |
| 串口 | 波特率 | 9600 8N1，无流控；NVIC 优先级 `(2U, 0U)` |
| 器件 | SDS011 | 激光粉尘传感器，数据帧 10 字节 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 波特率固定 9600 8N1；
  改动时传感器端必须
  同步，否则帧头与
  校验和全部失效。
- 重同步只在帧头位
  置；帧内丢字节会
  错位，直到下一帧
  头重新对齐。
- 主循环以 `HAL_Delay(10)`
  轮询 `frame_ready`；
  帧间隔约 1 秒时
  轮询延迟可忽略。
- 固件只监听自主上
  报，不发命令；需要
  查询模式时另行实现
  命令帧发送。

### 预期输出与故障排查

预期输出：`sds011 ready` 后，
每帧打印 `pm25_x10=NNNNN`
与 `pm10_x10=NNNNN`
（除以 10 为 µg/m³），
例如 `pm25_x10=00042`
表示 4.2 µg/m³；损坏
帧只打印 `bad frame`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 终端看不到打印 | PA9 同时接传感器 RX，打印字节进入传感器线 | 在 PA9 分接终端，或与传感器共线查看 |
| 只有 `bad frame` | 波特率不符、TX/RX 接反或校验和计算不一致 | 确认 9600 8N1，PA9 接传感器 RX、PA10 接传感器 TX |
| 只有 `sds011 ready` | 传感器未上报或接线错误 | 确认传感器上电且处于自主上报模式，检查共地 |
| 浓度恒为 `00000` | 传感器在洁净空气中或帧字段取错 | 核对小端组装：低字节在前，PM2.5 取 `f[2]`、`f[3]` |
| 偶发 `bad frame` | 帧内丢字节或干扰 | 保持 10 字节帧的完整接收，检查总线干扰 |

构建 VERIFIED（Round 41）。
硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证帧头重同步在真实中断下的硬件行为、调试打印与传感器共线时的硬件行为、以及 `frame_index` 与 `frame_ready` 非 `volatile` 时主循环读取的硬件行为。
## 深度文档（Round 68）

### 原理

本页讲单字节中断
重武装、帧处理与
下一帧收集之间的
竞争窗口，以及校验
和的覆盖范围。
`uart_init` 武装一次
单字节中断接收，
`HAL_UART_RxCpltCallback`
在每条路径末尾都
重新武装一次：帧
头位非 `0xAA` 的
丢弃路径与正常
收集路径都重武装。
主循环每 10 ms 轮
询 `frame_ready`，置
位后先清零再调
`process_frame`。9600
8N1 每字节 10 位，
10 字节帧在空中
约 10.42 ms；主循
环的 10 ms 轮询
决定帧被处理的最
大延迟。

`process_frame` 直接
读共享 `frame` 数组，
不做拷贝。主循环
清零 `frame_ready`
后，ISR 可以开始
收集下一帧并写入
`frame[0]`，而
`process_frame` 仍在
读 `frame[1]` 至
`frame[9]`，两段访
问交叠。`frame`、
`frame_index` 与
`frame_ready` 不是
`volatile`，只有
`rx_byte` 是。校验
和累加 `f[1]` 至
`f[6]`，含 `f[6]`：
`f[6]` 的值参与和
但不做固定值检查；
`f[8]` 完全不参与
校验。`f[0]`、`f[1]`
与 `f[9]` 做固定
值检查，`f[7]` 与
累加和比对。浓度
按小端组装后用
`print_u16` 固定
输出 5 位零补数字，
`pm25_x10` 上限
65535 对应
6553.5 µg/m³。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉；接 SDS011 RX 与调试打印 |
| PA10 | USART1 RX | 同上，AF7_USART1；接 SDS011 TX |
| 串口 | 波特率 | 9600 8N1，无流控；NVIC 优先级 `(2U, 0U)` |
| 器件 | SDS011 | 激光粉尘传感器，数据帧 10 字节 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 单字节中断每次
  回调后重武装；
  漏重武装一次就
  停止接收。
- `process_frame` 读
  共享 `frame` 而非
  拷贝；需要消除
  竞争时先拷贝
  10 字节再处理。
- `f[6]` 参与校验
  和但不做固定值
  检查；`f[8]` 不
  参与校验。
- 10 字节帧空中
  约 10.42 ms，主
  循环 10 ms 轮询
  的延迟可接受，
  帧间隔更密时
  改中断处理。

### 预期输出与故障排查

预期输出：`sds011 ready` 后，
每帧打印 `pm25_x10=NNNNN`
与 `pm10_x10=NNNNN`
（除以 10 为 µg/m³），
例如 `pm25_x10=00042`
表示 4.2 µg/m³；损坏
帧只打印 `bad frame`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 偶发 `bad frame` 但传感器正常 | 下一帧收集与 `process_frame` 读共享 `frame` 交叠 | 拷贝帧后再处理 |
| 接收一段时间后停止 | 某条回调路径漏重武装单字节接收 | 确认两条路径都重武装 |
| 只有 `sds011 ready` | 传感器未上报或接线错误 | 确认传感器上电且处于自主上报模式，检查共地 |
| 浓度恒为 `00000` | 传感器在洁净空气中或帧字段取错 | 核对小端组装：低字节在前，PM2.5 取 `f[2]`、`f[3]` |

构建 VERIFIED（Round 41）。
硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证单字节重武装在真实中断下的硬件行为、帧处理与下一帧收集竞争窗口的硬件行为、以及校验和覆盖范围在真实帧下的硬件行为。

## 深度文档（Round 69）

### 原理

本页讲传感器接法、帧的字段与被动监听的边界。固件不向传感器发命令，只收它自主发送的 10 字节数据帧，串口波特率为 9600 8N1。接收用单字节中断：`HAL_UART_RxCpltCallback` 每次收到一个字节就重新武装一次，`frame_index` 为 0 时只接受 `0xAA` 开头，其余字节丢弃后继续等帧头。凑满 10 字节后置 `frame_ready`，主循环每 10 ms 轮询一次并处理整帧。

帧的布局为 `AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB`：PM2.5 占字节 2 至 3，PM10 占字节 4 至 5，均为小端、单位 0.1 µg/m³，打印时除以 10 得 µg/m³。`process_frame` 检查 `f[0]` 为 `0xAA`、`f[1]` 为 `0xC0`、`f[9]` 为 `0xEB`，再用 `f[1]` 至 `f[6]` 的和与 `f[7]` 比对；`f[6]` 与 `f[8]` 的固定值不检查。校验失败打印 `bad frame`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉；本例只用于打印报告 |
| PA10 | USART1 RX | 同上，AF7_USART1；接传感器 TX |
| 串口 | 传感器链路 | 9600 8N1，无流控，NVIC 优先级 `(2U, 0U)` |
| 器件 | SDS011 | 10 字节数据帧，被动接收，不发命令 |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB（`stm32f407.ld`） |

接线要交叉：传感器的 TX 接 PA10，传感器的 RX 接 PA9。调试报告与传感器共用 USART1，报告走阻塞发送，接收走单字节中断。八个实例中没有 `SystemClock_Config`。

### 关键参数与调优

- `SDS011_FRAME_LEN` 为 10，帧头同步只看首字节 `0xAA`；帧中间丢字节时整帧错位，下一帧仍从下一个 `0xAA` 重新同步。
- 主循环轮询间隔为 `HAL_Delay(10)`，9600 8N1 下一帧在空中约 10.42 ms，处理延迟由轮询粒度决定。
- `print_u16` 固定输出 5 位零补数字加换行，`pm25_x10` 与 `pm10_x10` 共用这一格式；上限 65535 对应 6553.5 µg/m³。
- 没有帧超时：半帧停在缓冲里时固件继续等下一个字节，不打印、不复位帧索引。

### 预期输出与故障排查

预期输出：先打印一次 `sds011 ready`，随后每收到一帧打印 `pm25_x10=NNNNN` 与 `pm10_x10=NNNNN`，或在帧无效时打印 `bad frame`。`pm25_x10` 除以 10 即 PM2.5 浓度（µg/m³），`pm10_x10` 除以 10 即 PM10 浓度。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 只有 `sds011 ready` | 传感器未发送数据，或 TX/RX 接反 | 核对 PA10 接传感器 TX、PA9 接传感器 RX |
| 持续 `bad frame` | 波特率不是 9600，或帧中间丢字节 | 核对 9600 8N1，确认传感器供电稳定 |
| 浓度值恒为 0 | 传感器未在采样，或帧的浓度字段为 0 | 确认传感器工作状态，勿当作干净空气读数 |
| 读数偶发跳变 | 处理下一帧与收集下一帧交叠 | 以多帧趋势判断，单帧跳变不单独定论 |
| 串口无输出 | 波特率不是 9600，或 TX 接错引脚 | 按引脚表核对 PA9 与 9600 8N1 |

构建 VERIFIED（Round 41）。
硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证单字节重武装的硬件行为、帧头同步与校验在真实帧下的硬件行为、以及共用串口打印的硬件行为。

## 深度文档（Round 70）

### 原理

本页讲帧头同步的边界、校验的覆盖范围与帧缓冲的共享。固件不向传感器发命令，只收它自主发送的 10 字节数据帧，串口波特率为 9600 8N1。接收用单字节中断：`HAL_UART_RxCpltCallback` 每次收到一个字节就重新武装一次，`frame_index` 为 0 时只接受 `0xAA` 开头，其余字节丢弃后继续等帧头；帧中间的 `0xAA` 不触发重同步，会按数据字节存入 `frame`。凑满 10 字节后置 `frame_ready`，主循环每 10 ms 轮询一次并处理整帧。

帧的布局为 `AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB`：PM2.5 占字节 2 至 3，PM10 占字节 4 至 5，均为小端、单位 0.1 µg/m³，打印时除以 10 得 µg/m³。`frame_checksum_ok` 把 `f[1]` 至 `f[6]` 求和与 `f[7]` 比对，`f[6]`（PM10 高字节）在求和内，`f[8]`（固定 0x00）不检查。`process_frame` 先清 `frame_ready` 再读 `frame`，而中断回调可能同时在往 `frame` 写下一帧，两边共用同一缓冲，没有互斥。`uart_init` 在打印 `sds011 ready` 之前就使能中断并武装接收，早期到达的字节同样被收集。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉；本例只用于打印报告 |
| PA10 | USART1 RX | 同上，AF7_USART1；接传感器 TX |
| 串口 | 传感器链路 | 9600 8N1，无流控，NVIC 优先级 `(2U, 0U)` |
| 器件 | SDS011 | 10 字节数据帧，被动接收，不发命令 |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB（`stm32f407.ld`） |

接线要交叉：传感器的 TX 接 PA10，传感器的 RX 接 PA9。调试报告与传感器共用 USART1，报告走阻塞发送，接收走单字节中断。八个实例中没有 `SystemClock_Config`。

### 关键参数与调优

- `SDS011_FRAME_LEN` 为 10，帧头同步只看首字节 `0xAA`；帧中间丢字节时整帧错位，下一帧仍从下一个 `0xAA` 重新同步。
- 9600 8N1 下每字节 10 位，一字节约 1.0417 ms，一帧约 10.42 ms；主循环轮询间隔为 `HAL_Delay(10)`，处理延迟由轮询粒度决定。
- `print_u16` 固定输出 5 位零补数字加换行，`pm25_x10` 与 `pm10_x10` 共用这一格式；上限 65535 对应 6553.5 µg/m³。
- 没有帧超时：半帧停在缓冲里时固件继续等下一个字节，不打印、不复位帧索引。

### 预期输出与故障排查

预期输出：先打印一次 `sds011 ready`，随后每收到一帧打印 `pm25_x10=NNNNN` 与 `pm10_x10=NNNNN`，或在帧无效时打印 `bad frame`。`pm25_x10` 除以 10 即 PM2.5 浓度（µg/m³），`pm10_x10` 除以 10 即 PM10 浓度。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 只有 `sds011 ready` | 传感器未发送数据，或 TX/RX 接反 | 核对 PA10 接传感器 TX、PA9 接传感器 RX |
| 持续 `bad frame` | 波特率不是 9600，或帧中间丢字节 | 核对 9600 8N1，确认传感器供电稳定 |
| 浓度值恒为 0 | 传感器未在采样，或帧的浓度字段为 0 | 确认传感器工作状态，勿当作干净空气读数 |
| 读数偶发跳变 | 处理下一帧与收集下一帧交叠 | 以多帧趋势判断，单帧跳变不单独定论 |
| 串口无输出 | 波特率不是 9600，或 TX 接错引脚 | 按引脚表核对 PA9 与 9600 8N1 |

构建 VERIFIED（Round 41）。
硬件行为 INCONCLUSIVE：未烧录、未连接真实 SDS011 验证帧头同步与校验覆盖范围的硬件行为、帧缓冲共享的硬件行为、以及共用串口打印的硬件行为。

## 深度文档（Round 71）

### 原理

本页讲接收重装链、打印回压与截断帧失步。`uart_init` 用 `HAL_UART_Receive_IT` 武装一次单字节接收，`HAL_UART_RxCpltCallback` 每收到一字节就再次调用 `HAL_UART_Receive_IT` 重装，两个调用的返回值都没检查。重装失败（例如 `HAL_BUSY`）时接收链静默中断，`frame_ready` 永远不再置位，`main` 只会空转。打印一帧要发 `pm25_x10=` 9 字节加 `print_u16` 的 6 字节，再加 `pm10_x10=` 9 字节加 6 字节，共 30 字节；9600 8N1 下每字节 10 位，打印耗时约 300 / 9600 = 31.25 ms。帧本身 10 字节约 10.42 ms。打印时间约为帧时间的 3 倍，帧到达快于约 32 帧每秒时主循环跟不上，`frame` 缓冲会被下一帧覆盖。`frame_index` 只在收满 10 字节后归零，若传感器中途停发，`frame_index` 卡在中间值，下一帧的 `0xAA` 会被当作数据存入 `frame[frame_index]`，只有凑满 10 字节后才处理这帧拼凑出来的内容。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉；接传感器 RX |
| PA10 | USART1 RX | 同上，AF7_USART1；接传感器 TX |
| 串口 | 传感器链路 | 9600 8N1，无流控，中断优先级 2 |
| 帧 | 数据帧 | 10 字节：`AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB` |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 只使能 USART1 时钟，PA9/PA10 的 GPIO 配置与 NVIC 使能在 `main.c` 的 `uart_init` 里。浓度字段小端，单位 0.1 µg/m³，打印值除以 10 得 µg/m³。

### 关键参数与调优

- 重装链没有返回值检查：要保证接收不中断需在回调里检查 `HAL_UART_Receive_IT` 的返回值并在失败时重新武装。
- 打印回压上限约 32 帧每秒：提高打印速率需缩短输出或改用 DMA 发送，或把打印移到独立串口。
- 截断帧会让 `frame_index` 卡在中间：要恢复同步需给帧收集加超时，超时后把 `frame_index` 归零等待下一个 `0xAA`。
- 校验覆盖 `f[1..6]`，`f[8]` 不参与校验；`f[6]` 的非零值会使校验失败。

### 预期输出与故障排查

预期输出：`sds011 ready` 后，每收一帧打印 `pm25_x10=NNNNN` 与 `pm10_x10=NNNNN`（各 5 位加换行），校验或帧头不符时打印 `bad frame`。打印一组约耗时 31.25 ms。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 收到几帧后永久无输出 | `HAL_UART_Receive_IT` 重装失败且返回值未检查 | 检查重装返回值，失败时重新武装 |
| 帧率提高后读数错乱 | 打印 31.25 ms 长于帧周期 10.42 ms，缓冲被覆盖 | 降低帧率或改用 DMA 发送 |
| 偶发 `bad frame` 后长时间无帧 | 截断帧使 `frame_index` 卡在中间 | 加帧收集超时，超时后等待下一个 `0xAA` |
| 串口无输出 | 波特率不是 9600，或 TX 接错引脚 | 按引脚表核对 PA9 与 9600 8N1 |

构建 VERIFIED（Round 71，`arm-none-eabi-size`：text 26060，data 9，bss 1116，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证接收重装链与打印回压在真实 SDS011 链路上的硬件行为。

## 深度文档（Round 72）

### 原理

本页讲帧字段解码、单位换算与中断只收字节。数据帧为 10 字节：`AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB`，浓度字段小端，单位 0.1 µg/m³。`process_frame` 用 `frame[3] << 8 | frame[2]` 还原 PM2.5、`frame[5] << 8 | frame[4]` 还原 PM10，打印的 `pm25_x10` 与 `pm10_x10` 就是原始整数，读数除以 10 得 µg/m³，例如原始值 250 对应 25.0 µg/m³。`print_u16` 恒发 5 位十进制，`uint16_t` 最大值 65535 对应显示上限 6553.5 µg/m³。校验 `frame_checksum_ok` 把 `f[1]` 至 `f[6]` 相加存入 `uint8_t`，溢出按模 256 折回，与 `f[7]` 比较；命令字与两个浓度字段参与校验，`f[6]` 也参与，帧头 `f[0]`、帧尾 `f[9]` 与 `f[8]` 都不参与，`f[8]` 取非零值时只要其余字节校验通过仍被接受。`HAL_UART_RxCpltCallback` 只做字节收集：把 `rx_byte` 存入 `frame[frame_index]`，收满 10 字节后置 `frame_ready` 并重新武装单字节接收；`frame_index == 0` 时非 `0xAA` 的字节直接丢弃。`process_frame` 在主循环里运行，不在中断里。固件从不向传感器发送命令，只被动监听。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉；接传感器 RX |
| PA10 | USART1 RX | `GPIO_AF7_USART1`，推挽，高速，不上拉；接传感器 TX |
| 串口 | 传感器链路 | 9600 8N1，无流控，中断优先级 2 |
| 帧 | 数据帧 | 10 字节：`AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB` |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 只使能 USART1 时钟，PA9/PA10 的 GPIO 配置与 NVIC 使能在 `main.c` 的 `uart_init` 里，`HAL_UART_Receive_IT` 武装一次单字节接收。调试打印与传感器共用 USART1，同一对引脚、同一波特率 9600。

### 关键参数与调优

- 浓度字段小端且单位为 0.1 µg/m³：解析时先按小端组字，再除以 10 换算，`pm25_x10=00250` 对应 25.0 µg/m³。
- 校验覆盖 `f[1..6]` 且按模 256 折回：`f[8]` 不参与校验，要严格校验需在 `process_frame` 里补 `f[8] == 0` 的检查。
- 中断只收集字节、主循环解析：把解析移到中断会让打印阻塞接收，当前分工是为避免丢字节。
- 固件只被动监听：传感器不发帧时串口只有 `sds011 ready`，要数据需传感器本身处于上报状态。

### 预期输出与故障排查

预期输出：`sds011 ready` 后，每收一帧打印 `pm25_x10=NNNNN` 与 `pm10_x10=NNNNN`（各 5 位加换行），校验或帧头不符时打印 `bad frame`。浓度读数除以 10 得 µg/m³。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 浓度数值整体差一个数量级 | 读数是 0.1 µg/m³ 单位的原始值 | 打印值除以 10 再解释 |
| 字节序颠倒的浓度 | 低字节与高字节组字顺序写反 | 按 `frame[3] << 8 \| frame[2]` 复核小端组字 |
| `f[8]` 非零仍被接受 | 校验不覆盖 `f[8]` | 在 `process_frame` 里补 `f[8] == 0` 检查 |
| 只有 `sds011 ready` 无数据 | 固件只被动监听，传感器未上报 | 确认传感器处于上报状态与 PA9/PA10 交叉接线 |

构建 VERIFIED（Round 72，`arm-none-eabi-size`：text 26060，data 9，bss 1116，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证帧字段解码与中断字节收集在真实 SDS011 链路上的硬件行为。

## 深度文档（Round 73）

### 原理

本页讲 `volatile` 声明的不一致与 `frame_ready` 的置位清零分工。`rx_byte` 声明为 `volatile uint8_t`，但 `frame`、`frame_index`、`frame_ready` 都是普通静态量：`HAL_UART_RxCpltCallback` 在中断里写 `frame[frame_index]`、递增 `frame_index`、收满 10 字节后置 `frame_ready`，主循环在 `HAL_Delay(10)` 之间读 `frame_ready`、清零它再调 `process_frame`。`rx_byte` 的 `volatile` 保证每次回调读到新字节，而 `frame_ready` 没有 `volatile`，编译器在优化时可以把主循环的读缓存，靠 `HAL_Delay` 的函数调用来刷新不是语言层面的保证。`frame_index` 为 0 时非 `0xAA` 的字节直接丢弃并重新武装，不写入 `frame`；收满一帧后 `frame_index` 立即回到 0，下一帧的字节可以马上写进同一块 `frame`，`process_frame` 读到的是主循环清零 `frame_ready` 之后的状态。固件从不向传感器发送命令，只被动监听，调试打印与传感器共用 USART1 的 PA9/PA10 与 9600 波特率。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉；接传感器 RX |
| PA10 | USART1 RX | `GPIO_AF7_USART1`，推挽，高速，不上拉；接传感器 TX |
| 串口 | 传感器链路 | 9600 8N1，无流控，中断优先级 2 |
| 帧 | 数据帧 | 10 字节：`AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB` |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 只使能 USART1 时钟，PA9/PA10 的 GPIO 配置与 NVIC 使能在 `main.c` 的 `uart_init` 里，`HAL_UART_Receive_IT` 武装一次单字节接收。调试打印与传感器共用 USART1，同一对引脚、同一波特率 9600。

### 关键参数与调优

- 只有 `rx_byte` 带 `volatile`：`frame_ready` 与 `frame_index` 跨中断共享，生产实现应把它们声明为 `volatile`。
- `frame_ready` 由中断置位、主循环清零：清零必须先于 `process_frame`，否则下一帧的置位会被清掉。
- `frame_index` 收满即回 0：`frame` 与下一帧共享，`process_frame` 的读取窗口只在主循环一侧。
- 接收每字节重装一次单字节中断：重装返回值未检查，失败时接收链会停住。

### 预期输出与故障排查

预期输出：`sds011 ready` 后，每收一帧打印 `pm25_x10=NNNNN` 与 `pm10_x10=NNNNN`（各 5 位加换行），校验或帧头不符时打印 `bad frame`。浓度读数除以 10 得 µg/m³。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 收到帧后 `frame_ready` 似乎永不被看到 | `frame_ready` 无 `volatile`，主循环读被优化缓存 | 把 `frame_ready` 与 `frame_index` 声明为 `volatile` |
| 解析到上一帧的残留字节 | `frame_index` 回 0 后新帧写入同一块 `frame` | 确认清零 `frame_ready` 在 `process_frame` 之前，且解析读完后再等下一帧 |
| 收到几帧后永久无输出 | `HAL_UART_Receive_IT` 重装失败且返回值未检查 | 检查重装返回值，失败时重新武装 |
| 只有 `sds011 ready` 无数据 | 固件只被动监听，传感器未上报 | 确认传感器处于上报状态与 PA9/PA10 交叉接线 |
| 串口无输出 | 波特率不是 9600，或 TX 接错引脚 | 按引脚表核对 PA9 与 9600 8N1 |

构建 VERIFIED（Round 73，`arm-none-eabi-size`：text 26060，data 9，bss 1116，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `volatile` 声明不一致与 `frame_ready` 置位清零分工在真实 SDS011 链路上的硬件行为。

## 深度文档（Round 74）

### 原理

本页讲帧首同步与取模校验和。`HAL_UART_RxCpltCallback` 只在 `frame_index == 0U` 时检查同步字节：非 `0xAA` 的字节直接丢弃并重新武装，不写入 `frame`；一旦进入帧内，`0xAA` 也按普通数据字节存入，帧内不做重同步。收满 10 字节后 `frame_index` 立即回 0 并置 `frame_ready`，下一帧的字节可以马上写进同一块 `frame`。`frame_checksum_ok` 用 `uint8_t sum` 累加 `f[1]` 至 `f[6]`，求和在 `uint8_t` 宽度内取模 256，再与 `f[7]` 比较；`process_frame` 另查 `frame[0] == 0xAA`、`frame[1] == 0xC0`、`frame[9] == 0xEB`，`f[8]` 不参与任何检查。浓度按小端组字：`pm25_x10 = (frame[3] << 8) | frame[2]`，`pm10_x10 = (frame[5] << 8) | frame[4]`，单位 0.1 µg/m³。`print_u16` 用 `char buf[6]` 恒发 5 位十进制加换行。`uart_init` 在 `HAL_UART_Init` 后先设 NVIC 优先级 2、使能 `USART1_IRQn`，再武装一次单字节 `HAL_UART_Receive_IT`；回调在每条路径末尾都重新武装一次，返回值未检查。主循环以 `HAL_Delay(10)` 轮询 `frame_ready`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉；接传感器 RX |
| PA10 | USART1 RX | `GPIO_AF7_USART1`，推挽，高速，不上拉；接传感器 TX |
| 串口 | 传感器链路 | 9600 8N1，无流控，中断优先级 2 |
| 帧 | 数据帧 | 10 字节：`AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB` |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 只使能 USART1 时钟。PA9/PA10 的 GPIO 配置、NVIC 使能与首次接收武装都在 `main.c` 的 `uart_init` 里。调试打印与传感器共用 USART1，同一对引脚、同一波特率 9600。`frame`、`frame_index`、`frame_ready` 为普通静态量，仅 `rx_byte` 带 `volatile`。

### 关键参数与调优

- 同步检查只在帧首：帧内丢字节后整帧错位，只能等下一帧的 `0xAA` 重新对齐。
- 校验和在 `uint8_t` 内取模 256：`f[1..6]` 之和超过 255 时按模比较，扩帧长需同步改求和范围。
- `f[8]` 不检查：保留字节非零的帧仍被接受，严格校验需补 `f[8] == 0`。
- 每字节重装单字节接收：重装失败且返回值未检查时接收链会停住。

### 预期输出与故障排查

预期输出：`sds011 ready` 后，每收一帧打印 `pm25_x10=NNNNN` 与 `pm10_x10=NNNNN`（各 5 位加换行），校验或帧头不符时打印 `bad frame`。浓度读数除以 10 得 µg/m³。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 丢一个字节后连续多帧 `bad frame` | 帧内不重同步，错位帧只能等下一帧 `0xAA` | 确认帧内字节计数与帧长 10 一致 |
| 校验和看似正确但帧仍被拒 | 求和在 `uint8_t` 内取模 256，手工按整型求和结果不同 | 按 `uint8_t` 累加复核 `f[1..6]` |
| `f[8]` 非零仍被接受 | `process_frame` 未检查 `f[8]` | 补 `f[8] == 0` 检查 |
| 收到几帧后永久无输出 | `HAL_UART_Receive_IT` 重装失败且返回值未检查 | 检查重装返回值，失败时重新武装 |
| 只有 `sds011 ready` 无数据 | 固件只被动监听，传感器未上报 | 确认传感器处于上报状态与 PA9/PA10 交叉接线 |
| 串口无输出 | 波特率不是 9600，或 TX 接错引脚 | 按引脚表核对 PA9 与 9600 8N1 |

构建 VERIFIED（Round 74，`arm-none-eabi-size`：text 26060，data 9，bss 1116，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证帧首同步与取模校验和在真实 SDS011 链路上的硬件行为。

## 深度文档（Round 75）

### 原理

本页讲浓度解码与帧处理节律。数据帧共 10 字节：`AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB`，浓度是小端序、单位 0.1 µg/m³ 的整数，`process_frame` 用 `(uint16_t)frame[3] << 8 | frame[2]` 与 `(uint16_t)frame[5] << 8 | frame[4]` 解出 `pm25_x10` 与 `pm10_x10`，打印时不除以 10。帧中的两个保留字节 `frame[6]` 与 `frame[8]` 不参与校验，`process_frame` 只检查帧头 `0xAA`、命令 `0xC0`、帧尾 `0xEB` 与校验和。接收以单字节中断方式进行：`HAL_UART_RxCpltCallback` 每收到一字节就重新武装一次 1 字节接收，`frame_index` 满 10 后回 0 并置 `frame_ready`。主循环以 `HAL_Delay(10)` 轮询消费 `frame_ready`，处理完再清 0，所以处理与接收并行。串口为 9600 8N1，10 字节帧的传输时间约 10.4 ms，与主循环 10 ms 轮询同量级。`print_u16` 固定输出 5 位零填充数字。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| 器件 | SDS011 | PM2.5 / PM10 传感器，数据帧 10 字节 |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld` |
| 串口 | 传感器链路 | 9600 8N1，无流控，`USART1_IRQn` 优先级 2 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART1 时钟。`uart_init` 在 `main.c` 中配置 PA9/PA10 并使能 USART1 中断，`USART1_IRQHandler` 调用 `HAL_UART_IRQHandler`。`frame`、`frame_index`、`frame_ready` 都是文件作用域静态量。

### 关键参数与调优

- 浓度单位 0.1 µg/m³：`pm25_x10` 除以 10 才是 µg/m³，报表换算时统一处理。
- 保留字节不校验：`frame[6]` 与 `frame[8]` 的值不影响通过，协议扩展时先确认厂商定义。
- 单字节接收重武装：回调末尾必须重新调用 `HAL_UART_Receive_IT`，漏掉一次接收即停摆。
- 主循环轮询 10 ms：帧处理延迟上限约一个轮询周期，高速上报时处理时间要小于帧间隔。

### 预期输出与故障排查

预期输出：先打印 `sds011 ready`，每收到一帧有效数据打印 `pm25_x10=NNNNN` 与 `pm10_x10=NNNNN`，校验或帧头帧尾不符时打印 `bad frame`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 浓度值偏小 10 倍 | 把 `pm25_x10` 当作 µg/m³ 直接使用 | 打印或换算时除以 10 |
| 收到帧却打印 `bad frame` | 帧头、命令、帧尾或校验和不符 | 按帧格式逐字节核对 10 字节内容 |
| 接收在某处停摆 | 回调末尾未重新武装 1 字节接收 | 核对 `HAL_UART_RxCpltCallback` 的重武装调用 |
| 串口无输出 | 波特率不是 9600，或 RX 接错引脚 | 按引脚表核对 PA10 与 9600 8N1 |

构建 VERIFIED（Round 75，`arm-none-eabi-size`：text 26060，data 9，bss 1116，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证浓度解码与帧处理节律在真实 SDS011 链路上的硬件行为。

## 深度文档（Round 76）

### 原理

本页讲帧同步与中断/主循环的交接。`HAL_UART_RxCpltCallback` 只在 `frame_index == 0` 时检查字节是否为 `0xAA`：非 `0xAA` 的字节直接丢弃并重新武装，`0xAA` 之后收到的任何字节都无条件写入 `frame`，中间出现噪声也不会重新同步，要等攒满 10 个字节才处理。`frame_index` 达到 10 后回 0 并置 `frame_ready`，主循环每 10 ms 轮询消费，处理完再清 0，`process_frame` 在主循环里执行，不在中断里。`frame_index` 与 `frame_ready` 是普通 `uint8_t`，只在中断里写、在主循环里读，没有 `volatile`；`rx_byte` 是 `volatile uint8_t`。每次回调末尾都重新武装一次 1 字节接收，`HAL_UART_Receive_IT` 的返回值未检查，武装失败时接收就永久停摆。`frame_checksum_ok` 把 `f[1]` 到 `f[6]` 用 `uint8_t` 累加（自然模 256 回绕）与 `f[7]` 比较，`f[8]` 不参与校验；源文件注释把帧写成 `AA C0 pm25_lo pm25_hi pm10_lo pm10_hi 00 00 checksum EB`，校验和在注释里的位置与代码比较的 `f[7]` 不一致，核对真实抓包时先确认传感器实际发送的校验和字节。浓度解码是小端序 0.1 µg/m³，`process_frame` 打印 `pm25_x10` 与 `pm10_x10` 不除以 10，`print_u16` 固定输出 5 位零填充。PA9/PA10 都配置了，但代码只收不发，没有下发任何命令帧。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| 器件 | SDS011 | PM2.5 / PM10 传感器，数据帧 10 字节 |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld`（FLASH 1 MiB / RAM 128 KiB，栈 0x400） |
| 串口 | 传感器链路 | 9600 8N1，无流控，`USART1_IRQn` 优先级 2 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART1 时钟。`uart_init` 在 `main.c` 中配置 PA9/PA10、使能 USART1 中断并武装第一次 1 字节接收，`USART1_IRQHandler` 调用 `HAL_UART_IRQHandler`。10 字节帧在 9600 波特率下约 10.4 ms，与主循环 10 ms 轮询同量级。

### 关键参数与调优

- 同步只看帧首 `0xAA`：帧中间的噪声会被当作帧的一部分，要等下一帧的 `0xAA` 重新同步，`bad frame` 的出现率即反映同步丢失的程度。
- 校验和索引与注释布局不一致：代码比较 `f[7]`，注释把校验和排在两个 0 之后，改校验逻辑前先用抓包确认传感器的实际字节位置。
- `frame_ready`/`frame_index` 无 `volatile`：中断写主循环读的共享量依赖编译器不缓存，换编译器或优化等级时先复核。
- 单字节重武装是接收的唯一续命路径：回调末尾的 `HAL_UART_Receive_IT` 漏掉一次，接收即停摆，检查重武装返回值能让故障可见。
- 浓度单位 0.1 µg/m³：`pm25_x10` 除以 10 才是 µg/m³，报表换算时统一处理，`print_u16` 的 5 位上限覆盖 65535。

### 预期输出与故障排查

预期输出：先打印 `sds011 ready`，每收到一帧有效数据打印 `pm25_x10=NNNNN` 与 `pm10_x10=NNNNN`，校验或帧头帧尾不符时打印 `bad frame`。传感器不上报时只有 `sds011 ready` 一行。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 收到几帧后永久无输出 | `HAL_UART_Receive_IT` 重装失败且返回值未检查 | 检查重装返回值，失败时重新武装 |
| 频繁 `bad frame` | 校验和字节位置与代码比较的 `f[7]` 不符，或帧中间混入噪声 | 用抓包确认校验和字节位置，核对 10 字节帧格式 |
| 只有 `sds011 ready` 无数据 | 固件只被动监听，传感器未上报 | 确认传感器处于上报状态与 PA9/PA10 交叉接线 |
| 浓度值偏小 10 倍 | 把 `pm25_x10` 当作 µg/m³ 直接使用 | 打印或换算时除以 10 |
| 串口无输出 | 波特率不是 9600，或 RX 接错引脚 | 按引脚表核对 PA10 与 9600 8N1 |

构建 VERIFIED（Round 76，`arm-none-eabi-size`：text 26060，data 9，bss 1116，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证帧首同步与校验和索引在真实 SDS011 链路上的硬件行为。
