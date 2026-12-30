# f429-chars

## Purpose

Run a plain-C floating-point GRU over fixed 30-point handwriting trajectories on an STM32F429 (Cortex-M4), classify each trajectory into one of 26 letters with a dense head, and print the prediction, confidence, and latency over USART2.

## Principle

The data shape is fixed before any logic: a trajectory is `static const int16_t trajectory[30][2]`, each point in milli-units of the unit square in the range -1000..1000. Each point is normalized to a float in [-1, 1] by dividing by 1000.0f before it enters the GRU. The GRU state is `float hidden[100]`, zero-initialized for every run. The output is `float scores[26]`; the prediction is the argmax and confidence is the top score minus the second-best score, the same convention as `f429-mnist`.

The forward pass is standard GRU in plain C, input dimension 2, hidden dimension 100, 30 timesteps, then a dense head from 100 to 26:

```text
z = sigmoid(Wz*x + Uz*h + bz)
r = sigmoid(Wr*x + Ur*h + br)
n = tanh(Wn*x + Un*(r*h) + bn)
h = (1-z)*n + z*h
```

The candidate `n` is computed for all hidden units before any `h` is updated, because `n` reads the previous `h`. `gru_sigmoid` and `gru_tanh` use `approx_exp`, a range-reduced polynomial exponential. `expf` does not link in this toolchain: it is undefined without `-lm`, and with `-lm` the math library pulls in libc code that requires `_close`, which the copied `syscalls.c` does not provide. The approximation clamps its argument to [-20, 20] and reduces by powers of two, so the gates saturate instead of overflowing. No `-lm` is linked.

Weights are deterministic synthetic values, not trained parameters. `init_weights` seeds a xorshift32 PRNG with `0x12345678U` and fills each matrix in a fixed order with `(rng % 2001U) - 1000`, divided by 1000.0f, scaled by a per-matrix factor (0.1f for input, bias, and dense matrices, 0.05f for recurrent matrices). Accuracy on real handwriting is unmeasured. This instance is a from-scratch rewrite inspired by the upstream project `dizcza/stm32f429-chars` (MIT); no upstream code, models, or weights were copied.

This instance is a downgrade from the upstream design. There is no X-CUBE-AI runtime, no trained model, and no Discovery touchscreen input. Input is two hand-authored demo trajectories compiled into the firmware: an "A-like" stroke pattern (left stroke up, right stroke down, then a crossbar) and a "B-like" pattern (vertical spine, then two bumps). The clock is left at the `HAL_Init` default because `f429-mnist` defines no `SystemClock_Config` either. USART2 runs at 115200 baud, 8N1, on PA2 (TX) and PA3 (RX) in alternate function AF7, with blocking `HAL_UART_Transmit`. Latency is measured with `HAL_GetTick()` around `run_gru` only. Output uses manual string and float printing with no `printf` or `snprintf`.

## Wiring

No external devices are required. The Discovery touchscreen is not used.

| Signal | Pin | Notes |
| --- | --- | --- |
| USART2 TX | PA2 | AF7_USART2, 115200 8N1 |
| USART2 RX | PA3 | AF7_USART2, 115200 8N1 |
| Ground | GND | Common ground with the serial adapter |

## Expected Behavior

After reset the firmware prints `f429-chars start` once, then repeats every second, once for each demo trajectory:

```text
pattern=A-like
predicted='A' (index 0) confidence=0.1234
latency_ms=<value>
pattern=B-like
predicted='B' (index 1) confidence=0.1234
latency_ms=<value>
```

The letter and confidence shown here are placeholders for the format. With synthetic weights the predicted letter is a deterministic function of the generated weights and the trajectory; it is not evidence of handwriting recognition accuracy. `latency_ms` is the `HAL_GetTick()` difference in milliseconds around the GRU forward pass and dense head only.

## Build

```sh
cmake -S examples/stm32f4/f429-chars -B build/f429-chars -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4" && cmake --build build/f429-chars
```

The build produces `build/f429-chars/f429-chars.elf`. The linker script is `examples/stm32f4/cmake/stm32f429.ld` (FLASH 2 MiB at 0x08000000, RAM 256 KiB at 0x20000000). HAL sources are `hal`, `hal_gpio`, `hal_rcc`, `hal_cortex`, `hal_pwr`, `hal_uart`, and `hal_dma` (the shared `stm32f4xx_hal_conf.h` enables DMA and `hal_uart` references `HAL_DMA_*`). No CMSIS-NN or X-CUBE-AI sources are linked.

## Flash and Verify

Flashing is performed by the operator with their own probe; no flash step was run for this instance. After flashing, open a serial monitor at 115200 8N1 on the USART2 pins and confirm the startup line followed by repeating `pattern=A-like` and `pattern=B-like` blocks, each with a `predicted='X' (index N) confidence=<value>` line and a `latency_ms=<value>` line.

## Status

Build: VERIFIED in this session (clean cmake configure and build, exit 0, zero warnings; `run_gru`, `gru_sigmoid`, `gru_tanh`, and `approx_exp` present in the ELF symbol table). Hardware verification was not run: status is hardware INCONCLUSIVE. Accuracy on real handwriting data is unmeasured because the weights are synthetic.

## 深度文档（Round 60）

### 原理

本页讲门控函数的数值实现与两阶段更新顺序。轨迹点是 `int16_t` 千分比坐标，
`run_gru` 每步把 `trajectory[step][0]` 与 `[1]` 除以 `1000.0f` 归一化到
`[-1, 1]`，再分别算更新门 `gate_z` 与重置门 `gate_r`。两个门都走
`gru_sigmoid`，它由 `approx_exp` 构成：`1.0f / (1.0f + approx_exp(-x))`。
候选状态 `candidate` 用 `gru_tanh`，形式是 `1.0f - 2.0f / (approx_exp(2.0f * x) + 1.0f)`，
与 `tanh(x) = (e^{2x} - 1) / (e^{2x} + 1)` 等价。

`approx_exp` 先把输入钳到 `[-20, 20]`，再以 `ln(2)` 为基做区间约化：
`k = (int32_t)(x * 1.4426950408889634f)`，余量 `r` 落回 `[-ln2/2, ln2/2]`
后用 6 阶多项式求 `e^r`，最后按 `k` 的符号循环乘 `2.0f` 或 `0.5f`。
钳位使门在极端输入下饱和，指数本身不溢出。

更新分两个循环。第一循环只算 `gate_z` 与 `gate_r`，第二循环算 `candidate`，
其中 `u_n` 的输入是 `gate_r[k] * hidden[k]`，读的是上一步的 `hidden`。
第三循环才把 `hidden[j] = (1.0f - gate_z[j]) * candidate[j] + gate_z[j] * hidden[j]`
写回。`run_gru` 开头 `memset(hidden, 0, sizeof(hidden))`，每次运行都从零状态
开始。密集头在 30 步之后以 `dense_b[j]` 起算，累加 100 项 `dense_w * hidden`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | AF7_USART2，推挽，高速，115200 8N1 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH | 程序区 | `0x08000000`，2 MiB |
| RAM | 数据区 | `0x20000000`，256 KiB |

### 关键参数与调优

- `INPUT_DIM` 为 2、`HIDDEN_DIM` 为 100、`NUM_STEPS` 为 30、`NUM_CLASSES` 为 26；
  `_Static_assert` 校验两条轨迹各有 30 点，改步数时表与宏要同步。
- 权重由 `init_weights` 以 `rng_state = 0x12345678U` 的 xorshift32 填充，
  输入与偏置缩放 `0.1f`，循环矩阵缩放 `0.05f`；改种子或顺序会改变全部预测。
- `approx_exp` 钳位为 `±20.0f`，多项式 6 阶；放宽钳位只会让饱和更晚，
  循环乘 `2.0f` 的次数随 `|k|` 线性增长。
- `report` 的 `confidence` 是 `scores[best] - scores[second]`，`second` 初值
  为 `-1`；`latency_ms` 只包住 `run_gru`，不含打印。主循环每轮 `HAL_Delay(1000)`。

### 预期输出与故障排查

预期输出：`f429-chars start`，随后每秒打印 `pattern=A-like` 与 `pattern=B-like`
各一个块，每块含 `predicted='X' (index N) confidence=<值>` 与 `latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 两条轨迹预测相同 | 合成权重对两种轨迹给出同一 argmax | 属于演示权重行为，另行评估精度 |
| `confidence` 为 0 | 最高分与次高分并列，`best` 不在并列时更新 | 检查 `scores` 分布，确认并列 |
| `latency_ms` 长期为 0 | 推理在同一毫秒节拍内完成 | 用更细的计时器复测，1 ms 粒度下属预期 |
| 第二次运行结果受上次影响 | `hidden` 未清零，上一轮状态残留 | 保持 `run_gru` 开头的 `memset` |
| 串口无任何输出 | PA2 / PA3 未配 AF7_USART2，或波特率不为 115200 | 核对 `HAL_UART_MspInit` 与 `uart_init` |

构建 VERIFIED（Round 59，本会话干净构建，`run_gru`、`gru_sigmoid`、`gru_tanh`、
`approx_exp` 均在 ELF 符号表中）。硬件行为 INCONCLUSIVE：未烧录、未验证
`approx_exp` 钳位与区间约化在真实轨迹上的门值、两阶段更新的 `hidden` 序列、
以及合成权重下 `pattern=A-like` 与 `pattern=B-like` 的预测与置信度的硬件行为。

## 深度文档（Round 61）

### 原理

本页讲启动顺序、默认时钟与手工打印辅助。`main` 先调 `HAL_Init()`，
再 `uart_init()`，然后 `init_weights()`，最后打印 `f429-chars start`。
代码里没有 `SystemClock_Config`，SysTick 与 UART 波特率生成都沿用
`HAL_Init` 留下的默认时钟；`HAL_GetTick()` 的 1 ms 粒度与
`HAL_Delay(1000)` 的主循环节拍都依赖这个默认节拍。`init_weights`
以固定顺序填充 `w_z`、`w_r`、`w_n`、`u_z`、`u_r`、`u_n`、`b_z`、
`b_r`、`b_n`、`dense_w`、`dense_b`，顺序改变会让每条轨迹的预测都变。

`uart_write` 用 `HAL_UART_Transmit` 加 `HAL_MAX_DELAY` 阻塞发送，
长度由 `strlen` 决定。`print_uint` 用 `char buf[11]` 从下标 10 倒写，
`value == 0U` 时单独写一个 `'0'`。`print_float4` 先处理负号，再把
小数部分乘 `10000.0f` 加 `0.5f` 四舍五入；`frac >= 10000U` 时进位
回 `whole`。`report` 的 `latency_ms` 只包住 `run_gru`，不含打印；
主循环每轮 `HAL_Delay(1000)`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |

### 关键参数与调优

- `INPUT_DIM` 为 2、`HIDDEN_DIM` 为 100、`NUM_STEPS` 为 30、
  `NUM_CLASSES` 为 26；两条轨迹各 30 点由 `_Static_assert` 校验。
- `init_weights` 种子固定 `0x12345678U`，输入与偏置缩放 `0.1f`，
  循环矩阵缩放 `0.05f`；改种子或填充顺序，全部预测随之改变。
- `print_float4` 固定 4 位小数。`frac >= 10000U` 的进位只在
  `0.99995` 附近触发，删除进位判断会让该边界打印 `x.10000`。
- `uart_write` 的 `HAL_MAX_DELAY` 表示发送不超时；串口故障时
  `main` 会停在打印处，后续轨迹不再出现。

### 预期输出与故障排查

预期输出：`f429-chars start`，随后每秒打印 `pattern=A-like` 与
`pattern=B-like` 各一个块，每块含 `predicted='X' (index N) confidence=<值>`
与 `latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 串口无任何输出 | `HAL_Init` 后未调 `uart_init`，或 PA2 / PA3 未配 AF7 | 核对 `main` 顺序与 `HAL_UART_MspInit` |
| 打印卡住不再换行 | `uart_write` 的 `HAL_MAX_DELAY` 等待发送完成 | 检查 USART2 时钟与波特率是否一致 |
| 小数位出现 `10000` | `print_float4` 删除了 `frac >= 10000U` 进位判断 | 恢复进位回 `whole` 的分支 |
| `confidence` 带负号 | `print_float4` 对负值先发 `-` 再取绝对值 | 核对 `best` 与 `second` 的扫描顺序 |
| `latency_ms` 长期为 0 | 1 ms 粒度内完成，计时分辨率不足 | 用更细的计时器复测 |

构建 VERIFIED（Round 59，本会话干净构建，`run_gru`、`gru_sigmoid`、`gru_tanh`、
`approx_exp` 均在 ELF 符号表中）。硬件行为 INCONCLUSIVE：未烧录、未验证
默认时钟下 SysTick 的 1 ms 节拍与 `HAL_Delay(1000)` 的实际间隔、
`print_float4` 在 `frac >= 10000U` 边界的进位打印、以及启动顺序下
两条轨迹首次预测的硬件行为。

## 深度文档（Round 62）

### 原理

本页讲 `report` 的 argmax 扫描与置信度定义。`report` 先打印
`pattern=` 与名称，再取 `start = HAL_GetTick()`，`run_gru` 之后取差值
`elapsed`，计时只包住推理。扫描从 `i = 1` 到 `NUM_CLASSES - 1`，比较
一律是严格 `>`：`scores[i] > scores[best]` 时把旧 `best` 记为
`second` 并更新 `best`，否则当 `second < 0` 或 `scores[i] > scores[second]`
时更新 `second`。首个最大值胜出，并列时 `best` 不变，`second` 取并列值，
`confidence = scores[best] - scores[second]` 为 0。按构造 `second` 恒为
非最优分中最大者，置信度不为负。`best` 映射为字母 `'A' + best`，
同时打印 `index` 与 `confidence`。`scores[26]` 是 `report` 的栈上局部量，
两条轨迹的扫描互不影响；主循环顺序固定为 `A-like`、`B-like`，
`HAL_Delay(1000)` 在两块打印之后才执行。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |

### 关键参数与调优

- `NUM_CLASSES` 为 26，扫描范围 `1` 至 `25`；`best` 初值 0，`second` 初值 `-1`，
  第一次迭代后 `second` 必被赋值。
- 扫描用严格 `>`，改成 `>=` 会让最后一个并列分夺走 `best`，字母随之改变。
- `confidence` 是两个 `float` 的差，打印走 `print_float4` 四位小数。
- `latency_ms` 只含 `run_gru`，不含 `pattern=` 打印与结果打印；两块报告
  之间的间隔主要由 `HAL_Delay(1000)` 决定。

### 预期输出与故障排查

预期输出：`f429-chars start`，随后每秒打印 `pattern=A-like` 与
`pattern=B-like` 各一个块，每块含 `predicted='X' (index N) confidence=<值>`
与 `latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `confidence` 为 0 | 最高分与次高分并列，严格 `>` 保留首个最大值 | 检查 `scores` 分布，确认并列而非计算错误 |
| 字母与 index 不一致 | 字母映射 `'A' + best` 被改动 | 保持字母与 `index` 共用同一个 `best` |
| `second` 停在 `-1` | 扫描范围或 `second < 0` 分支被改动 | 保持 `i` 从 1 扫到 25，`second` 初值为 `-1` |
| `latency_ms` 包含打印时间 | `start` 被移到 `pattern=` 打印之前 | 保持先打印名称再取 `HAL_GetTick()` |

构建 VERIFIED（Round 59，本会话干净构建，`run_gru`、`gru_sigmoid`、`gru_tanh`、
`approx_exp` 均在 ELF 符号表中）。硬件行为 INCONCLUSIVE：未烧录、未验证
严格 `>` 扫描下并列分数的 `best` 与 `second` 选取、置信度差值在
真实权重下的硬件行为、以及两块报告间 `HAL_Delay(1000)` 的实际间隔。

## 深度文档（Round 63）

### 原理

本页讲权重填充的数值分布与随机数消耗。`fill_weights` 把每个元素写成
`((int32_t)(rng_next() % 2001U) - 1000) / 1000.0f * scale`：取模结果
`0` 至 `2000` 减 `1000` 后落在 `-1000` 至 `1000`，再除以 `1000.0f` 得
`-1.0f` 至 `1.0f`，步长 `0.001f`，两端点都可取到。`scale` 分两档：
输入矩阵 `w_z`、`w_r`、`w_n` 与全部偏置和 `dense_w` 用 `0.1f`，
循环矩阵 `u_z`、`u_r`、`u_n` 用 `0.05f`，循环权重量级只有输入的一半。
条数决定消耗：`w_*` 各 `100 * 2 = 200`，`u_*` 各 `100 * 100 = 10000`，
`b_*` 各 `100`，`dense_w` 为 `26 * 100 = 2600`，`dense_b` 为 `26`，
合计 `33526` 次 `rng_next`，其中 `u_*` 三张矩阵占 `30000` 次。
`init_weights` 只在 `main` 里调一次，`rng_state` 在此复位为
`0x12345678U`，之后整个运行期不再复位，`rng_next` 的 xorshift
状态按固定填充顺序单调推进。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |

### 关键参数与调优

- 填充步长 `0.001f * scale`：`w_*` 与偏置步长 `0.0001f`，`u_*`
  步长 `0.00005f`；两端点 `-scale` 与 `+scale` 都在取值范围内。
- 填充顺序固定为 `w_z`、`w_r`、`w_n`、`u_z`、`u_r`、`u_n`、`b_z`、
  `b_r`、`b_n`、`dense_w`、`dense_b`，`u_*` 占总消耗的约九成，
  前面任何一张表的条数变化都会错位其后全部权重。
- 填充后不做归一化或裁剪，`scale` 就是各张量的量级上限。
- `init_weights` 只调一次，`rng_state` 不在主循环复位，两条轨迹
  共用同一组权重。

### 预期输出与故障排查

预期输出：`f429-chars start`，随后每秒打印 `pattern=A-like` 与
`pattern=B-like` 各一个块，每块含 `predicted='X' (index N) confidence=<值>`
与 `latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 两次烧录预测不同 | `rng_state` 初值 `0x12345678U` 被改动 | 恢复固定种子，确认 `init_weights` 只调一次 |
| 权重超出 `±scale` | 取模改成 `% 2000U` 或偏移改成 `-999` | 恢复 `% 2001U` 与 `- 1000`，两端点各一个 |
| 只有少数权重变化 | 填充顺序或某张表条数被改动 | 按 `w_*`、`u_*`、`b_*`、`dense_*` 顺序核对条数 |
| 循环权重量级过大 | `u_*` 的 `scale` 改成 `0.1f` | 恢复 `u_*` 用 `0.05f`，与输入矩阵拉开量级 |

构建 VERIFIED（Round 59）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `fill_weights` 分布下 `u_*` 三张矩阵占 `33526` 次随机数消耗的硬件行为、两端点 `-scale` 与 `+scale` 实际取到与否、以及固定种子下两条轨迹预测的硬件行为。

## 深度文档（Round 64）

### 原理

本页讲输入缩放、状态复位与单步计算量。轨迹点是 `int16_t` 千分比
坐标，`run_gru` 每步把 `trajectory[step][0]` 与 `[1]` 各除以
`1000.0f`，千分比 `1000` 映为 `1.0f`，步长为 `0.001f`。`run_gru`
开头 `memset(hidden, 0, sizeof(hidden))`，`A-like` 与 `B-like` 各自
从零状态开始，两次运行互不残留。单步内三个门各有一层
`j` 循环配 `k` 循环：`gate_z`、`gate_r`、`candidate` 每门
`100 * 100 = 10000` 次乘加，合计每步 `30000` 次，30 步共
`900000` 次，密集头再加一次 `26 * 100 = 2600` 次。门函数每步
共调 `approx_exp` 300 次：两个门各 100 次，`gru_tanh` 100 次。

`approx_exp` 先把输入钳到 `[-20, 20]`，再以 `ln(2)` 约化：
`k = (int32_t)(x * 1.4426950408889634f)`，余量 `r` 超过
`0.34657359f`（`ln(2) / 2`）时 `k` 增减 1 并把 `r` 拉回
`[-ln(2)/2, ln(2)/2]`，随后 6 阶多项式求 `e^r`，最后按 `k`
的符号循环乘 `2.0f` 或 `0.5f`。`print_float4` 先发负号再取
绝对值，整数部分截断，小数部分乘 `10000.0f` 加 `0.5f` 四舍
五入，`frac >= 10000U` 时进位回 `whole` 并把 `frac` 减 10000。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |

### 关键参数与调优

- 输入缩放固定 `/1000.0f`，`INPUT_DIM` 为 2、`HIDDEN_DIM`
  为 100、`NUM_STEPS` 为 30；两条轨迹各 30 点由
  `_Static_assert` 用 `sizeof` 行数校验，少写一行即编译失败。
- `hidden` 的清零在 `run_gru` 内，每次调用都执行；移到
  `main` 只清一次会让 `B-like` 继承 `A-like` 的终态。
- 每步 `30000` 次乘加与 300 次 `approx_exp` 是固定成本，
  `latency_ms` 的量级由步数与隐藏维度的平方决定。
- `approx_exp` 钳位 `±20.0f`、约化阈值 `0.34657359f`、
  多项式最高 `r^6` 项系数 `0.0013888889f`；放宽钳位只推迟
  饱和，循环乘 `2.0f` 的次数随 `|k|` 线性增长。
- 代码没有 `SystemClock_Config`，时钟沿用 `HAL_Init` 默认；
  `print_float4` 的进位只在小数部分接近 `0.99995` 时触发。

### 预期输出与故障排查

预期输出：`f429-chars start`，随后每秒打印 `pattern=A-like` 与
`pattern=B-like` 各一个块，每块含 `predicted='X' (index N) confidence=<值>`
与 `latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `B-like` 预测受 `A-like` 影响 | `hidden` 清零被移到 `main` | 保持清零在 `run_gru` 开头 |
| 输入门值整体偏小 | 缩放改成 `/100.0f` 或 `/10000.0f` | 恢复 `/1000.0f`，千分比映为 `[-1, 1]` |
| 小数位出现 `10000` | 删除了 `frac >= 10000U` 进位判断 | 恢复进位回 `whole` 的分支 |
| 编译报轨迹行数断言 | 某条轨迹少写或多写一行 | 补齐 30 行，`_Static_assert` 随之通过 |
| 极端输入下门值溢出 | `approx_exp` 钳位被放宽 | 恢复 `±20.0f` 钳位 |

构建 VERIFIED（Round 59）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `/1000.0f` 缩放与 `hidden` 每轮清零下两条轨迹独立性的硬件行为、`approx_exp` 钳位与区间约化在真实输入下的门值、以及 `print_float4` 进位边界的打印。

## 深度文档（Round 65）

### 原理

本页讲权重填充顺序、静态内存布局与门更新的先后。
`init_weights` 只有一条 xorshift32 状态流，填充顺序固定为
`w_z`、`w_r`、`w_n`、`u_z`、`u_r`、`u_n`、`b_z`、`b_r`、
`b_n`、`dense_w`、`dense_b`，共抽取 `33526` 个随机数。
每个矩阵用自己的缩放：输入、偏置与密集矩阵为 `0.1f`，
循环矩阵为 `0.05f`。换一个填充顺序，状态流从该处起
全部错位，后面的每个权重都随之改变，预测结果也会改变。

静态数组的字节数如下：三个循环矩阵 `u_*` 各
`100 * 100 * 4 = 40000` 字节，合计 `120000` 字节；
`dense_w` 为 `26 * 100 * 4 = 10400` 字节；`w_*` 合计
`2400` 字节，`b_*` 合计 `1200` 字节，`dense_b` 为
`104` 字节；`hidden`、`gate_z`、`gate_r`、`candidate`
四个状态数组合计 `1200` 字节。权重与状态约 `135304`
字节，占 F429 的 256 KiB RAM 约一半。`run_gru` 先算
全部 `gate_z` 与 `gate_r`，再算 `candidate`，最后才
更新 `hidden`；`candidate` 读的是旧的 `hidden` 与
`gate_r[k] * hidden[k]`，把三个循环合并成一个就会
读到部分已经更新的状态。

`report` 先打印 `pattern=` 再计时，计时只围住
`run_gru`。argmax 用严格大于比较，分数并列时保留
先出现者；`second` 初值为 `-1`，非新最大值时才更新
第二名，`confidence` 为最高分减第二名，并列时为 0。
两条轨迹的范围：`A-like` 的 `x` 在 `-800` 至 `850`、
`y` 在 `-900` 至 `1000`，后 6 点 `y` 恒为 `-200`；
`B-like` 的 `x` 在 `-600` 至 `450`、`y` 在 `-850`
至 `850`，前 10 点 `x` 恒为 `-600`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |

### 关键参数与调优

- 填充顺序与种子 `0x12345678U` 共同决定全部权重；
  顺序、种子、缩放改动任意一处，预测都随之改变。
- `HIDDEN_DIM` 的改动按平方增长：循环矩阵每改动
  一次，内存与每步乘加都按 `HIDDEN_DIM * HIDDEN_DIM`
  变化，先核算 RAM 再改。
- `print_uint` 用 `buf[11]` 逆序填位，`0` 走单独
  分支写一个 `'0'`；打印范围为无符号 32 位。
- 代码没有 `SystemClock_Config`，`latency_ms` 的
  量级由默认时钟与步数、隐藏维度的平方决定。

### 预期输出与故障排查

预期输出：`f429-chars start`，随后每秒打印 `pattern=A-like`
与 `pattern=B-like` 各一个块，每块含 `predicted='X' (index N) confidence=<值>`
与 `latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 改动一处填充顺序后全部预测变化 | 随机数状态流整体错位 | 恢复 `w_z` 至 `dense_b` 的固定顺序 |
| `confidence=0.0000` | 最高分与第二名并列 | 保留严格大于比较，知晓并列时置信度为 0 |
| `HIDDEN_DIM` 增大后链接失败或运行异常 | 循环矩阵内存按平方增长 | 先核算 `120000` 字节量级的 RAM 占用 |
| 候选值读到更新后的状态 | 三个门循环被合并 | 保持先算门与候选、最后更新 `hidden` |

构建 VERIFIED（Round 59）。
硬件行为 INCONCLUSIVE：未烧录、未验证权重填充顺序与单条随机数状态流下两条轨迹预测的硬件行为、门更新顺序在真实输入下的硬件行为、以及并列分数时 `confidence` 为 0 的打印。

## 深度文档（Round 66）

### 原理

本页讲指数近似的量程折减、定点打印的进位处理与
计时分辨率。`approx_exp` 先把自变量钳到 `[-20, 20]`，
再用 `k = (int32_t)(x * 1.4426950408889634f)` 取整部
分，`r` 为剩余小数部分；`r` 超出 `±0.34657359f`
时把 `k` 挪一位并把 `r` 扣回或加回 `ln 2`，保证
多项式只在 `[-ln2/2, ln2/2]` 内求值。多项式是
六阶泰勒展开，`result` 最后按 `k` 的符号循环乘
`2.0f` 或 `0.5f`。`gru_sigmoid` 与 `gru_tanh`
都走这条近似路径，门值的饱和行为由钳位决定，
而不是由 `expf` 的溢出行为决定。

`print_float4` 把浮点数拆成整数部与四位小数：
`frac` 用 `+ 0.5f` 四舍五入，`frac >= 10000U`
时扣回 10000 并给整数部加 1；小数部分按逆序
补零到四位，负号单独先行打印。`print_uint` 用
`buf[11]` 逆序填位，`0` 走单独分支。`report`
先打印 `pattern=`，计时只围住 `run_gru`，
`HAL_GetTick()` 分辨率是 1 ms，`latency_ms`
是整数毫秒差。主循环两条轨迹各跑一次后
`HAL_Delay(1000)`，所以串口周期约为 1 秒加
两次推理时间。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本实例只发送，接收端未使用 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |
| 时钟 | 系统时钟 | 无 `SystemClock_Config`，`HAL_Init` 默认时钟 |

### 关键参数与调优

- `NUM_STEPS` 与 `HIDDEN_DIM` 决定每步乘加量：
  每步约 `3 * HIDDEN_DIM * HIDDEN_DIM` 次乘加，
  再加密集头 `26 * HIDDEN_DIM` 次；改动前先
  估算 `latency_ms` 的量级。
- `approx_exp` 的钳位 `±20` 与多项式阶数共同
  决定门饱和点；门值在极端输入下趋向 0 或 1，
  轨迹点归一化到 `[-1, 1]` 后实际自变量远小于
  钳位范围。
- 轨迹数据是 `int16_t` 千分单位，`run_gru` 除
  以 `1000.0f` 归一化；新增轨迹时保持
  `-1000` 至 `1000` 范围并用 `_Static_assert`
  校验点数等于 `NUM_STEPS`。
- 串口参数固定 115200 8N1；`HAL_UART_Transmit`
  用 `HAL_MAX_DELAY` 阻塞发送，打印期间不做
  其他工作。

### 预期输出与故障排查

预期输出：`f429-chars start` 后每秒打印两个
块，每块为 `pattern=A-like` 或 `pattern=B-like`，
随后 `predicted='X' (index N) confidence=<四位小数>`
与 `latency_ms=<整数毫秒>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `latency_ms` 恒为 0 或 1 | 推理时间小于 1 ms 量级或计时只围住 `run_gru` | 以 1 ms 分辨率理解该值；对比改动前后多次采样 |
| `confidence=0.0000` | 最高分与第二名并列 | 严格大于比较保留先出现者，知晓并列时置信度为 0 |
| `confidence` 出现负值 | 不应出现，`best` 恒为最大值 | 检查 argmax 循环与 `second` 更新分支 |
| 串口无输出 | PA2 未接串口适配器 TX 或波特率不符 | 确认 115200 8N1 与共地，检查 `HAL_UART_MspInit` 的 AF7 配置 |
| 改动轨迹后预测全变 | 权重由固定种子与填充顺序决定，轨迹只是输入 | 区分权重变化与输入变化，恢复种子与填充顺序后再对比 |

构建 VERIFIED（Round 59）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `approx_exp` 量程折减在真实输入下的门饱和行为、计时 1 ms 分辨率下的 `latency_ms` 读数、以及 `print_float4` 进位路径的串口打印。

## 深度文档（Round 67）

### 原理

本页讲门控方程的构成、权重填充的
顺序敏感性与引脚配置的归属。
`run_gru` 每步先算两个门：

- `gate_z[j] = sigmoid(b_z[j] + w_z[j]·x + u_z[j]·hidden)`
- `gate_r[j] = sigmoid(b_r[j] + w_r[j]·x + u_r[j]·hidden)`

再算候选 `candidate[j] = tanh(b_n[j] + w_n[j]·x + u_n[j]·(gate_r ⊙ hidden))`，
其中候选循环按源下标 `k` 取
`gate_r[k] * hidden[k]`，复位门作用
于历史状态的每个分量。最后
`hidden[j] = (1 - gate_z[j]) * candidate[j] + gate_z[j] * hidden[j]`，
`gate_z` 保留旧状态的比例。`gru_sigmoid`
与 `gru_tanh` 都经 `approx_exp`，
`gru_tanh(x) = 1 - 2 / (exp(2x) + 1)`。
每轮 `run_gru` 开头 `memset` 清零
`hidden`，密集头只看最后一
步的 `hidden`。

权重由 `fill_weights` 依次填充
`w_z`、`w_r`、`w_n`（比例 0.1）、
`u_z`、`u_r`、`u_n`（比例 0.05）、
`b_z`、`b_r`、`b_n`（比例 0.1）、
`dense_w`、`dense_b`（比例 0.1），
共 33526 个浮点数。每值取
`((rng % 2001) - 1000) / 1000 * scale`，
范围含端点在 `[-scale, scale]`。
同一条 xorshift32 流顺序消费，
改动任一组长度或比例都会改变
后续全部权重。两条轨迹的形状
不同：`trajectory_a` 前 23 点沿
弧线、后 7 点水平线 `y=-200`；
`trajectory_b` 前 10 点竖线
`x=-600`、其后折线。输入除以
`1000.0f` 归一化到 `[-1, 1]`。

引脚配置归属与另外六个实例
不同：`uart_init` 只填
`uart_handle` 字段，PA2/PA3
由 `HAL_UART_MspInit` 配置；
其余实例在 `main.c` 的
`uart_init` 里配引脚，MSP
只使能时钟。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上；本实例只发送 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |
| 时钟 | 系统时钟 | 无 `SystemClock_Config`，`HAL_Init` 默认时钟 |

### 关键参数与调优

- 填充顺序即权重身份：任何
  长度或比例改动都重排随机
  流，预测会整体变化。先固定
  顺序再改数值。
- `NUM_STEPS`、`HIDDEN_DIM`
  与 `NUM_CLASSES` 决定静态
  权重数组尺寸；轨迹长度由
  `_Static_assert` 校验等于
  `NUM_STEPS`。
- 门控用 `approx_exp` 近似，
  不是 `expf`；极端输入下门
  值饱和由 `±20` 钳位决定。
- `HAL_UART_Init` 与
  `HAL_UART_Transmit` 的返回
  值不检查，发送用
  `HAL_MAX_DELAY` 阻塞。

### 预期输出与故障排查

预期输出：`f429-chars start` 后
每约 1 秒两个块，`pattern=A-like`
或 `pattern=B-like`，随后
`predicted='X' (index N) confidence=<四位小数>`
与 `latency_ms=<整数毫秒>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 改动填充顺序后两条轨迹预测都变 | 随机流被重排，权重整体改变 | 恢复填充顺序与比例后再对比 |
| `hidden` 跨轮残留 | `run_gru` 开头清零被误删 | 确认每次推理前 `memset(hidden, 0, ...)` |
| 串口无输出 | PA2/PA3 只在 MSP 配置，`HAL_UART_MspInit` 缺失或 AF 不对 | 检查 MSP 的 AF7_USART2 配置与 115200 8N1 |
| 预测恒为同一字母 | 权重未变化且两条轨迹都落入同一最大值 | 以确定性输出为准，检查轨迹数据是否按千分单位填写 |

构建 VERIFIED（Round 59）。
硬件行为 INCONCLUSIVE：未烧录、未验证门控方程在真实轨迹输入下的硬件行为、填充顺序重排后预测变化的硬件行为、以及 MSP 独占引脚配置的硬件行为。
## 深度文档（Round 68）

### 原理

本页讲 top-2 选优、轨迹
数据范围与耗时测量的
口径。`report` 用单趟
扫描维护 `best` 与
`second`：严格大于才
替换 `best`，等值时
不替换；`second` 在
`second < 0` 或分数
严格大于当前次优时
更新。`confidence` 是
`scores[best] - scores[second]`
的差值，等于两分相等
时差值为 0。预测字母
为 `'A' + best`，`best`
范围 0 至 25。`print_float4`
只在差值非负时被调用，
负号分支在本例中不触发。

两条轨迹各 30 点，
`_Static_assert` 校验
行数。`trajectory_a` 的
x 范围为 -800 至 850，
y 范围为 -900 至 1000；
`trajectory_b` 的 x 范围
为 -600 至 450，y 范围
为 -850 至 850。输入除
以 `1000.0f` 后落在
[-1, 1] 内，端点值
如 1000 与 -900 仍在
范围内。权重与轨迹
都只初始化一次，循环
中不重填；`run_gru` 每
次开头清零 `hidden`，
两条轨迹的推理互相
独立。

`latency_ms` 的口径是
`HAL_GetTick` 在 `run_gru`
前后各取一次，含 30 步
门控计算与密集头，不
含打印与轨迹取用。
主循环顺序为先报 A、
再报 B、再 `HAL_Delay(1000)`，
所以两块之间的间隔
约为 1000 ms 加两次
`latency_ms` 与打印耗时。
静态权重共 33526 个
`float`，占 134104 字节；
加上 `hidden`、`gate_z`、
`gate_r`、`candidate` 共
300 个 `float`，静态
浮点数据约 135304 字节，
在 F429 的 256 KiB RAM
内。PA3 只配置未使用，
本实例只发送。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上；只配置，未使用 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |
| 时钟 | 系统时钟 | 无 `SystemClock_Config`，`HAL_Init` 默认时钟 |

### 关键参数与调优

- `confidence` 是最高分
  与次高分的差，不是
  概率；差值为 0 表示
  并列最高分，`best`
  保留先出现的下标。
- `latency_ms` 只覆盖
  `run_gru`；比较不同
  构建时固定同一口径，
  打印耗时不在内。
- 轨迹坐标按千分单位
  填写，`_Static_assert`
  只校验行数，不校验
  范围；改坐标时确认
  除以 1000 后仍在
  [-1, 1] 内。
- 权重随机流种子固定
  为 `0x12345678U`，输出
  每次复位应一致；不一致
  先查填充顺序。

### 预期输出与故障排查

预期输出：`f429-chars start` 后
每约 1 秒两个块，`pattern=A-like`
或 `pattern=B-like`，随后
`predicted='X' (index N) confidence=<四位小数>`
与 `latency_ms=<整数毫秒>`。
`confidence` 为 0 时表示
最高分并列。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `confidence=0.0000` | 两分并列最高，`best` 取先出现者 | 以并列为正常结果，检查分数是否确有相等 |
| 两次复位输出不同 | 权重填充顺序或种子被改动 | 恢复 `0x12345678U` 种子与填充顺序 |
| `latency_ms` 忽大忽小 | 含门控计算但不含打印，HAL tick 粒度为 1 ms | 多次取样看分布，勿用单次值比较 |
| 改轨迹后无新输出 | 行数改动触发 `_Static_assert` 或输入超出 [-1, 1] | 恢复 30 行并确认坐标范围 |

构建 VERIFIED（Round 59）。
硬件行为 INCONCLUSIVE：未烧录、未验证 top-2 并列时的硬件行为、静态浮点占用在真实 F429 上的硬件行为、以及耗时口径在真实 tick 下的硬件行为。

## 深度文档（Round 69）

### 原理

本页讲数据的形状、读数的含义与构建目标。输入是两条编译进固件的轨迹，每条 30 个点，每个点是两个 `int16_t` 毫单位坐标，范围 -1000 至 1000。`run_gru` 把每个坐标除以 `1000.0f` 后送入 GRU，隐状态 `hidden[100]` 在每次推理开头清零，两条轨迹互不影响。权重在 `init_weights` 中用固定种子 `0x12345678U` 的 xorshift32 生成一次，循环中不重填，所以同一固件每次复位都给出同一组权重与同一组预测。

输出的 `predicted` 是 26 个分数中最大的那个，字母为 `'A' + best`；`confidence` 是最高分与次高分的差，只表示两个分数的间隔，不表示概率，也不是准确率。权重是合成值而非训练值，预测对真实手写笔迹的意义未验证。`latency_ms` 用 `HAL_GetTick` 在 `run_gru` 前后各取一次，单位是毫秒，是整数 tick 差；打印与轨迹取用不在计时内。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 器件 | STM32F429 | `STM32F429xx`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB（`stm32f429.ld`） |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

引脚配置全部在 `stm32f4xx_hal_msp.c` 的 `HAL_UART_MspInit` 中完成，`main.c` 只负责串口参数与发送。八个实例中没有 `SystemClock_Config`，时钟取 `HAL_Init` 的复位默认值，`latency_ms` 的分辨率就是 1 ms tick。

### 关键参数与调优

- `NUM_STEPS`、`INPUT_DIM`、`HIDDEN_DIM`、`NUM_CLASSES` 决定轨迹长度、每点维度、隐层宽度与类别数；改动后要同步 `_Static_assert`、权重数组尺寸与 `dense_w` 尺寸，权重总数按 `3*HIDDEN_DIM*INPUT_DIM + 3*HIDDEN_DIM*HIDDEN_DIM + 3*HIDDEN_DIM + NUM_CLASSES*HIDDEN_DIM + NUM_CLASSES` 计算，当前为 33526 个 `float`。
- 权重缩放分两档：输入、偏置与密集层用 `0.1f`，循环矩阵用 `0.05f`；放大幅度会让门控更接近饱和，`approx_exp` 把参数钳在 [-20, 20]，门控趋向 0 或 1。
- `HAL_Delay(1000)` 决定两轮报告之间的间隔；`latency_ms` 本身不受此间隔影响。
- 新增轨迹时把点数保持为 `NUM_STEPS` 并补上 `_Static_assert`，坐标保持在 -1000 至 1000 以内。

### 预期输出与故障排查

预期输出：先打印一次 `f429-chars start`，随后每轮打印 `pattern=A-like`、`predicted='X' (index N) confidence=D.DDDD`、`latency_ms=M`，再打印同一格式的 `pattern=B-like` 三行，间隔约 1 秒。`confidence` 恒为四位小数，`latency_ms` 为非负整数。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 两轮预测每次复位都相同 | 权重由固定种子生成，轨迹写死在固件里 | 属预期行为；要变化需改种子或轨迹 |
| `confidence=0.0000` | 最高分与次高分相等或差小于 0.00005 | 属并列或近并列，`best` 取先遇到的 |
| `latency_ms=0` | 推理耗时小于 1 ms tick 分辨率 | 以 1 ms 为分辨率理解，勿当作零耗时 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |
| 预测字母与轨迹形状不符 | 合成权重未训练 | 属预期限制，本例只演示推理流程 |

构建 VERIFIED（Round 59）。
硬件行为 INCONCLUSIVE：未烧录、未验证合成权重预测在真实 F429 上的硬件行为、1 ms tick 分辨率下耗时读数的硬件行为、以及轨迹与维度改动后的硬件行为。

## 深度文档（Round 70）

### 原理

本页讲门控的数学、指数近似与数值的打印。每个时间步先算更新门 `z` 与复位门 `r` 的前激活，二者都用输入项 `w` 与上一隐状态 `hidden` 的全连接项 `u` 相加，再过 sigmoid。候选值 `n` 的前激活中，隐状态先乘复位门 `gate_r[k]` 再乘 `u_n`，过 `gru_tanh` 得候选。隐状态更新为 `hidden = (1 - gate_z) * candidate + gate_z * hidden`，即 `gate_z` 接近 1 时保留旧状态，接近 0 时采用候选值。`gru_sigmoid` 与 `gru_tanh` 都建立在 `approx_exp` 上：参数先钳到 [-20, 20]，再按 `k = (int32)(x * log2(e))` 拆成 `2^k` 与残差 `r`，残差超出 ±ln(2)/2 时把 `k` 增减 1 并把 `r` 拉回区间，五次多项式算 `exp(r)`，最后按 `k` 的符号乘或除以 2。钳位使 `exp` 的结果落在约 `4.85e-9` 至 `4.85e8` 之间，门控的输入再大也不会溢出。

权重由 `fill_weights` 按 `(rng_next() % 2001) - 1000` 除以 1000 再乘缩放生成，取值落在 [-1, 1] 乘缩放的整数千分位上。`print_float4` 先把小数部分乘 10000 加 0.5 四舍五入，`frac >= 10000` 时进位到整数部分，输出恒为四位小数。权重共 33526 个 `float`，占 134104 字节静态 RAM。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 器件 | STM32F429 | `STM32F429xx`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB（`stm32f429.ld`） |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

本例没有定时器与 DMA 配置：`HAL_Delay` 走 SysTick，`latency_ms` 取 `HAL_GetTick` 差值。`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。构建只链接 UART 相关 HAL 模块与 `hal_dma.c`，主程序未使用 DMA。

### 关键参数与调优

- `approx_exp` 的钳位 ±20 与残差阈值 ±0.34657359 决定近似的范围与精度边界；把钳位放宽会让 `2^k` 的循环次数增加，门控在极端输入下更接近 0 或 1。
- 权重缩放分两档：输入、偏置与密集层 `0.1f`，循环矩阵 `0.05f`；循环矩阵放大幅度会让隐状态在 30 步内更快饱和。
- `print_float4` 的进位处理只覆盖 `frac >= 10000` 的一格进位；负数先打印 `-` 再取绝对值，`-0.0` 形式不会出现。
- `rng_next` 的模数 2001 决定权重分布的离散档位；改种子只改变取样序列，不改变分布范围。
- `HAL_Delay(1000)` 决定两轮报告间隔；`latency_ms` 只覆盖 `run_gru`，不含打印。

### 预期输出与故障排查

预期输出：先打印一次 `f429-chars start`，随后每轮打印 `pattern=A-like`、`predicted='X' (index N) confidence=D.DDDD`、`latency_ms=M`，再打印同一格式的 `pattern=B-like` 三行，间隔约 1 秒。`confidence` 恒为四位小数。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `confidence` 恒为同一值 | 权重由固定种子生成，轨迹写死在固件里 | 属预期行为；要变化需改种子或轨迹 |
| `latency_ms=0` | 推理耗时小于 1 ms tick 分辨率 | 以 1 ms 为分辨率理解，勿当作零耗时 |
| 预测字母与轨迹形状不符 | 合成权重未训练 | 属预期限制，本例只演示推理流程 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 59）。
硬件行为 INCONCLUSIVE：未烧录、未验证门控与 `approx_exp` 在真实 F429 上的硬件行为、以及权重缩放改动后的硬件行为。

## 深度文档（Round 71）

### 原理

本页讲数值界限与随机数状态。`gru_sigmoid` 由 `approx_exp` 给出，`exp` 结果恒为有限正数，所以门值落在开区间 (0, 1) 内，永不取到 0 或 1。候选值 `gru_tanh` 落在 (-1, 1) 内。隐状态更新 `hidden = (1 - gate_z) * candidate + gate_z * hidden` 是凸组合，初值 0 也在 (-1, 1) 内，所以由归纳 `hidden` 在全部 30 步内恒在 (-1, 1) 内。密集层权重由 `fill_weights` 取 `((rng_next() % 2001) - 1000) / 1000.0f * 0.1f`，绝对值不超过 0.1，偏置绝对值不超过 0.1。100 项累加加偏置给出 `scores` 的绝对值小于 100 × 0.1 + 0.1 = 10.1。`confidence` 是最大值减次大值，恒不为负且小于 20.2。`print_float4` 因此只需处理个位到十位量级的整数部分，`frac >= 10000` 的进位路径仍是四舍五入必需的。

`rng_next` 是 xorshift32，三次移位异或。零状态是该变换的不动点，一旦状态为 0 之后恒为 0。`init_weights` 以 `0x12345678U` 播种，非零种子保证序列不锁死。权重按 `w_z`、`w_r`、`w_n`、`u_z`、`u_r`、`u_n`、三个偏置、`dense_w`、`dense_b` 的固定顺序填充，顺序变化会改变每个矩阵取到的随机数。`print_uint` 用 11 字节缓冲区 `buf[11]`，从下标 10 的 `'\0'` 倒写，最多 10 位十进制加终止符，恰好容纳 `uint32_t` 最大值 4294967295。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 器件 | STM32F429 | `STM32F429xx`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB（`stm32f429.ld`） |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。GPIO 配置归 MSP 层，`uart_init` 只填 `UART_HandleTypeDef`。本例无定时器与 DMA 配置，`HAL_Delay` 走 SysTick，`latency_ms` 取 `HAL_GetTick` 差值。

### 关键参数与调优

- 数值界限来自权重缩放与门值开区间：把循环矩阵缩放从 0.05f 放大，隐状态仍被凸组合钳在 (-1, 1) 内，界限不变，饱和速度变化。
- `confidence` 小于 20.2 是代码可推导的上界，不是训练指标；看到大于 20.2 的读数说明权重填充或密集层累加被改动过。
- 种子改动只改变取样序列，界限与分布范围不变；种子置 0 会让全部权重为 0，`scores` 只剩偏置项。
- `print_uint` 的 11 字节缓冲区按 `uint32_t` 满量程设计，改成打印 `uint64_t` 需同步放大缓冲区。

### 预期输出与故障排查

预期输出：先打印一次 `f429-chars start`，随后每轮打印 `pattern=A-like`、`predicted='X' (index N) confidence=D.DDDD`、`latency_ms=M`，再打印 `pattern=B-like` 的三行，间隔约 1 秒。`confidence` 恒为四位小数且不为负。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `confidence` 为负 | `best` 与 `second` 扫描顺序被改动 | 按 `report` 的严格大于比较复核次大值跟踪 |
| `confidence` 大于 20.2 | 权重缩放或密集层累加被改动 | 对照数值界限复核 `fill_weights` 的 scale 与 `dense_w` 累加 |
| 全部权重恒为 0 | 种子被置 0，xorshift 锁死 | 恢复非零种子 `0x12345678U` |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 71，`arm-none-eabi-size`：text 28544，data 9，bss 136812，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证数值界限与 xorshift 序列在真实 F429 上的硬件行为。

## 深度文档（Round 72）

### 原理

本页讲轨迹几何、输入缩放与权重量化网格。`run_gru` 把每个坐标除以 1000.0f 再送入门控，所以输入范围由轨迹表决定：A 轨迹 x 在 -800 至 850、y 在 -900 至 1000 之间，缩放后是 -0.85 至 1.0；B 轨迹 x 在 -600 至 450、y 在 -850 至 850 之间，缩放后是 -0.6 至 0.85。两条轨迹各 30 点，`_Static_assert` 在编译期锁住行数。A 轨迹前 23 步近似沿对角线爬升，点 23（850, -900）到点 24（500, -200）是一次跳变，x 变 -350、y 变 +700，是全程最大的单步位移；此后最后 6 个点全部落在 y = -200 的水平线上，x 从 500 以 -200 的步长递减到 -500。B 轨迹前 10 个点共用 x = -600，沿 y 从 -800 上升到 800。每次 `run_gru` 调用先 `memset(hidden, 0, ...)`，A 与 B 的推理互不继承隐状态，主循环交替报告时顺序可以任意调换。

权重不是连续分布：`fill_weights` 取 `((rng_next() % 2001U) - 1000) / 1000.0f * scale`，只有 2001 个离散取值。`scale` 为 0.1f 时步长 0.0001、范围 -0.1 至 0.1；循环矩阵 `u_z`、`u_r`、`u_n` 的 `scale` 为 0.05f 时步长 0.00005、范围 -0.05 至 0.05。`report` 先打印 `pattern=` 行，再取 `start`、跑 `run_gru`、取差值，所以 `latency_ms` 只覆盖 `run_gru` 本身，不含打印与 argmax 扫描。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 器件 | STM32F429 | `STM32F429xx`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB（`stm32f429.ld`） |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。GPIO 配置归 MSP 层，`uart_init` 只填 `UART_HandleTypeDef`。本例无定时器与 DMA 配置，`latency_ms` 取 `HAL_GetTick` 差值，`HAL_Delay(1000)` 在两轮报告之间等待约 1 秒。

### 关键参数与调优

- 轨迹坐标除以 1000 决定输入量级：改缩放因子会同时改变门控预激活与候选值，`confidence` 的分布随之改变。
- A 轨迹点 23 到点 24 的跳变是故意保留的形状特征；平滑这段跳变会改变 A 的预测，改轨迹前先记录原输出做对照。
- 权重量化网格只有 2001 个台阶：把模数 2001 改大只会加密台阶，不改变范围与种子序列的生成方式。
- `latency_ms` 只计时 `run_gru`：要测端到端时延需把 `start` 提前到 `pattern=` 打印之前。

### 预期输出与故障排查

预期输出：先打印一次 `f429-chars start`，随后每轮打印 `pattern=A-like`、`predicted='X' (index N) confidence=D.DDDD`、`latency_ms=M`，再打印 `pattern=B-like` 的三行，间隔约 1 秒。A 与 B 的预测各自由自己的轨迹决定，互不影响。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| A 与 B 预测互相影响 | `hidden` 未在每次 `run_gru` 前清零 | 在 `run_gru` 开头恢复 `memset(hidden, 0, ...)` |
| 修改轨迹后预测突变 | 点 23 到点 24 的跳变被平滑或坐标越界 | 对照轨迹表复核 30 个点的坐标与缩放 |
| `latency_ms` 包含打印耗时 | `start` 被移到 `pattern=` 打印之前 | 按 `report` 的先打印后计时复核计时区间 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 72，`arm-none-eabi-size`：text 28544，data 9，bss 136812，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证轨迹几何与权重量化网格在真实 F429 上的硬件行为。

## 深度文档（Round 73）

### 原理

本页讲静态存储、无堆分配与固定种子的确定性复现。全部权重与工作缓冲都是文件作用域静态量：`w_z`、`w_r`、`w_n` 各 200 个浮点数，`u_z`、`u_r`、`u_n` 各 10000 个，`b_z`、`b_r`、`b_n` 各 100 个，`dense_w` 2600 个，`dense_b` 26 个，共 33526 个浮点数，占 134104 字节；再加 `hidden`、`gate_z`、`gate_r`、`candidate` 四个 100 浮点数的缓冲共 1600 字节，两者合计 135704 字节，占 `arm-none-eabi-size` 报出的 BSS 136812 字节的大头。`main.c` 里没有 `malloc`、`calloc`、`free`，推理结果 `scores` 是 `report` 的栈上 26 浮点数数组，栈上只放这一处结果。`init_weights` 在主循环之前只调用一次，`rng_state` 固定为 `0x12345678U`，之后按 `w_z`、`w_r`、`w_n`、`u_z`、`u_r`、`u_n`、`b_z`、`b_r`、`b_n`、`dense_w`、`dense_b` 的顺序抽取 33526 次。复位后权重序列与首次运行完全相同，两条轨迹的预测因此是确定值，改动抽取顺序会同时改变全部权重。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 器件 | STM32F429 | `STM32F429xx`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB（`stm32f429.ld`） |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。GPIO 配置归 MSP 层，`uart_init` 只填 `UART_HandleTypeDef`。本例无定时器与 DMA 配置，`latency_ms` 取 `HAL_GetTick` 差值，`HAL_Delay(1000)` 在两轮报告之间等待约 1 秒。

### 关键参数与调优

- 权重只初始化一次且种子固定：把 `init_weights` 移入主循环会让每轮抽取序列继续推进，预测随轮次漂移。
- 静态量占 BSS 大头且全部清零后填充：新增静态数组会直接抬高 BSS，先看 `arm-none-eabi-size` 的 bss 再加。
- `scores` 是栈上数组：栈深度只由这一处决定，改 `NUM_CLASSES` 时同步检查栈余量。
- `latency_ms` 以 `HAL_GetTick` 的 1 ms 分辨率量化：短于 1 ms 的推理会报 0。

### 预期输出与故障排查

预期输出：先打印一次 `f429-chars start`，随后每轮打印 `pattern=A-like`、`predicted='X' (index N) confidence=D.DDDD`、`latency_ms=M`，再打印 `pattern=B-like` 的三行，间隔约 1 秒。复位后每轮输出与上一次运行逐行相同。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 同一轨迹预测随轮次变化 | `init_weights` 被移入主循环，抽取序列继续推进 | 把 `init_weights` 恢复到主循环之前只调用一次 |
| 复位后预测与此前运行不同 | 种子 `0x12345678U` 或抽取顺序被改动 | 对照 `init_weights` 的调用顺序与种子复核 |
| BSS 增大但功能未变 | 新增了文件作用域静态数组 | 用 `arm-none-eabi-size` 确认新增量，再决定是否改成栈上或动态分配 |
| `latency_ms` 恒为 0 | 推理耗时短于 1 ms，被 `HAL_GetTick` 量化为 0 | 用更高分辨率计时器复核，报告值本身不代表零耗时 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 73，`arm-none-eabi-size`：text 28544，data 9，bss 136812，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证静态存储布局与固定种子复现的确定性在真实 F429 上的硬件行为。

## 深度文档（Round 74）

### 原理

本页讲 argmax 扫描与手动数值打印。`report` 在 `run_gru` 返回后才做 argmax，`latency_ms` 的 `start`/`elapsed` 包住的只有 `run_gru`，扫描与打印都不计入。扫描用严格大于：`scores[i] > scores[best]` 时把旧 `best` 记入 `second` 再更新 `best`，否则 `second < 0 || scores[i] > scores[second]` 时更新 `second`。平局时先出现的下标保留 `best`，`confidence` 是 `scores[best] - scores[second]` 的差值，不是概率。`print_float4` 先处理符号，再取整数部分，分数部分按 `* 10000.0f + 0.5f` 四舍五入，`frac >= 10000U` 时进位到整数部分，末尾恒补 4 位小数。`print_uint` 用 `char buf[11]` 从下标 10 倒填，`value == 0U` 时单独写一个 `0`。两条轨迹都由 `_Static_assert` 保证恰好 30 行，编译期拦截行数漂移；A 的 x 范围 -800 至 850、y 范围 -900 至 1000，B 的 x 范围 -600 至 450、y 范围 -850 至 850，归一化后都在 [-1, 1] 内。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | `GPIO_AF7_USART2`，推挽，高速，不上拉；本例只发送 |
| 器件 | STM32F429 | `STM32F429xx`，`startup_stm32f429xx.s`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |
| 串口 | 调试输出 | 115200 8N1，无流控，`HAL_UART_Transmit` 阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3，`uart_init` 只填 `UART_HandleTypeDef`。无 `SystemClock_Config`，时钟停在 `HAL_Init` 默认值。`CMakeLists.txt` 链接 `hal_dma.c`，但本例不使用 DMA，UART 的 DMA 引用由该源文件满足。

### 关键参数与调优

- `latency_ms` 只含 `run_gru`：argmax 与打印在计时之后，要测端到端时延需把 `start` 提前并重新定义口径。
- `confidence` 是 top1 与 top2 的分数差：分数整体缩放会同比例改变它，比较置信度前先确认权重缩放未变。
- `print_float4` 的进位只在 `frac >= 10000U` 时发生：改小数位数时同步改 `buf[5]` 与循环次数。
- `_Static_assert` 只查行数：新增轨迹点仍需人工核对坐标范围在 -1000 至 1000 内。

### 预期输出与故障排查

预期输出：先打印一次 `f429-chars start`，随后每轮打印 `pattern=A-like`、`predicted='X' (index N) confidence=D.DDDD`、`latency_ms=M`，再打印 `pattern=B-like` 的三行，间隔约 1 秒。`confidence` 恒为非负四位小数。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `confidence` 出现负号 | `best` 与 `second` 的更新条件被改成非严格比较 | 恢复严格大于并复核 `second` 的初始化为 -1 |
| 末位小数偶发进位错误 | `frac >= 10000U` 的进位分支被删 | 按 `print_float4` 的进位逻辑复核 |
| 编译失败提示行数不符 | 轨迹表增删了行 | 按 `_Static_assert` 补回或删到 30 行 |
| `latency_ms` 包含扫描与打印 | `elapsed` 被移到 argmax 之后 | 把 `elapsed` 恢复到 `run_gru` 紧后 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 74，`arm-none-eabi-size`：text 28544，data 9，bss 136812，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 argmax 平局处理与四位小数进位打印在真实 F429 上的硬件行为。

## 深度文档（Round 75）

### 原理

本页讲指数近似与门控更新顺序。`approx_exp` 先把输入钳到 ±20，`k = (int32_t)(x * 1.4426950408889634f)` 按向零截断取整数部分，`r = x - k * ln2`，再把 `r` 折回 ±ln2/2 内（`0.34657359f`），用六次项 Horner 多项式求 `exp(r)`，最后按 `k` 的符号循环乘 2.0f 或 0.5f 恢复 `2^k`。`gru_sigmoid` 是 `1 / (1 + approx_exp(-x))`，`gru_tanh` 用恒等式 `1 - 2 / (exp(2x) + 1)`，两个激活函数都只依赖这一个近似。`rng_next` 是 xorshift32（移位 13、17、5），`fill_weights` 用 `rng_next() % 2001U - 1000` 除以 1000 再乘 `scale`，权重落在 `[-scale, scale]` 内。`run_gru` 每步先算全部 `gate_z` 与 `gate_r`，再算 `candidate`（其中用 `gate_r[k] * hidden[k]`），最后才更新 `hidden`，三趟循环的顺序保证候选计算读到的 `hidden` 仍是上一步的值。输入坐标先除以 1000.0f 归一化到 [-1, 1]，`hidden` 在每次 `run_gru` 开头 `memset` 清零。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | `GPIO_AF7_USART2`，推挽，高速，不上拉；本例只发送 |
| 器件 | STM32F429 | `STM32F429xx`，`startup_stm32f429xx.s`，`stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |
| 串口 | 调试输出 | 115200 8N1，无流控，`HAL_UART_Transmit` 阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。工具链用 `-mfpu=fpv4-sp-d16 -mfloat-abi=softfp`，浮点运算走硬件 FPU。`init_weights` 只在主循环前调用一次，种子固定为 `0x12345678U`，权重序列每次上电相同。

### 关键参数与调优

- `approx_exp` 的钳制边界 ±20：输入超出时指数被饱和，门控值趋于 0 或 1，检查异常门控前先看 `z_pre`/`r_pre` 量级。
- `k` 向零截断而非向下取整：负 `x` 时 `r` 可能接近 +ln2，折回分支处理该情形，改取整方式时两条折回分支要同步复核。
- 门控三趟循环不可合并：把 `candidate` 并进第一趟会让 `gate_r` 未算完就被使用，`hidden` 更新提前则候选读到新值。
- 权重范围由 `scale` 决定：输入权重 0.1f、 recurrent 权重 0.05f，改 `scale` 会同时改变全部同组权重分布。

### 预期输出与故障排查

预期输出：先打印一次 `f429-chars start`，随后每轮打印 `pattern=A-like` 与 `pattern=B-like` 各三行（预测、置信度、`latency_ms`），间隔约 1 秒。两轮结果在固定种子下每次上电相同。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 门控值恒为 0 或 1 | `approx_exp` 钳制生效或 `r` 折回分支丢失 | 检查输入量级与 `k` 截断后的 `r` 是否落在 ±ln2/2 内 |
| 两次上电预测不同 | `rng_state` 种子被改动或抽取顺序改变 | 恢复 `0x12345678U` 并按 `init_weights` 原顺序抽取 |
| 候选值与手算不符 | 三趟循环顺序被合并 | 恢复先门控、后候选、最后更新 `hidden` 的顺序 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 75，`arm-none-eabi-size`：text 28544，data 9，bss 136812，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证指数近似与三趟门控更新在真实 F429 上的硬件行为。

## 深度文档（Round 76）

### 原理

本页讲计算成本、内存占用与结果打印。`run_gru` 每步做两趟门控（各 `HIDDEN_DIM × HIDDEN_DIM` = 10000 次乘加）加一趟候选（10000 次），合计约 30000 次乘加，30 步约 900000 次，再加末层 `26 × 100` 的分类乘加。激活函数调用约 9000 次（每步 200 次 sigmoid、100 次 tanh），全部走 `approx_exp`。内存几乎全在循环权重上：三个 `u_*` 矩阵各 `100 × 100 × 4` 字节共约 120000 字节，占 `bss` 136812 的绝大部分；三个 `w_*` 矩阵共 2400 字节，`dense_w` 10400 字节，偏置与 `hidden`/`gate_z`/`gate_r`/`candidate` 约 2600 字节。`report` 的 `latency_ms` 只量 `run_gru` 本身，`HAL_GetTick()` 在调用前取起点、返回后取终点，argmax 与打印都不计入。argmax 用严格大于比较，平局时保留先出现的索引；`second` 记录其余分数的最大者，`confidence` 是 top1 与 top2 之差，恒不为负。`print_float4` 先取整再按 `* 10000.0f + 0.5f` 四舍五入，`frac >= 10000` 时进位到整部；负数先打印 `-` 再取绝对值，`-0.0f` 不走负数分支。轨迹坐标除以 1000.0f 归一化，取值范围约 -0.8 到 1.0。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | `GPIO_AF7_USART2`，推挽，高速，不上拉；本例只发送 |
| 器件 | STM32F429 | `STM32F429xx`，`startup_stm32f429xx.s`，`stm32f429.ld`（FLASH 2 MiB / RAM 256 KiB，栈 0x400） |
| 串口 | 调试输出 | 115200 8N1，无流控，`HAL_UART_Transmit` 阻塞发送，`HAL_MAX_DELAY` |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。工具链 `-mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=softfp`，浮点走硬件 FPU。`CMakeLists.txt` 只链接 UART 与 DMA 驱动，`stm32f4xx_hal_dma.c` 虽链接但本例未用 DMA。`init_weights` 只在主循环前调用一次，种子固定 `0x12345678U`，抽取顺序即 `w_z, w_r, w_n, u_z, u_r, u_n, b_z, b_r, b_n, dense_w, dense_b`。

### 关键参数与调优

- `HIDDEN_DIM` 100 是内存与算力的主旋钮：`u_*` 占用与每步乘加数都随它平方增长，翻倍会把 `bss` 推过 480 KiB RAM 之外并把单轮延迟放大约 4 倍。
- `latency_ms` 是毫秒级 `HAL_GetTick()` 差值：小于 1 ms 的变化不可见，比较优化前后时以多次平均为准。
- `print_float4` 的四舍五入只作用于小数部分：`confidence` 为 0.99995 量级时会进位显示为 1.0000，这是显示口径，不是分数突变。
- 权重抽取顺序不可调换：`fill_weights` 共享同一 `rng_state`，任意一处增删抽取都会让后续全部权重错位。
- `NUM_STEPS` 30 与两条轨迹的 `_Static_assert` 绑定：改步数时轨迹表行数要同步，否则编译直接拒绝。

### 预期输出与故障排查

预期输出：先打印一次 `f429-chars start`，随后每轮打印 `pattern=A-like` 与 `pattern=B-like` 各三行（预测字母与索引、置信度四位小数、`latency_ms`），间隔约 1 秒。固定种子下两次上电的预测与置信度相同，`latency_ms` 会随负载波动。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `latency_ms` 恒为 0 | 推理不足 1 ms 或 SysTick 未按预期运行 | 以多次平均观察，必要时改用微秒级计时复核 |
| 置信度显示 1.0000 但分数未变 | `print_float4` 小数部分进位 | 按四舍五入口径解读，必要时打印原始分数 |
| 增大 `HIDDEN_DIM` 后链接失败 | `u_*` 矩阵占满 RAM | 先算 `3 × HIDDEN_DIM² × 4` 字节再改宏 |
| 两次上电预测不同 | 权重抽取顺序被改动 | 恢复 `init_weights` 的抽取顺序与 `0x12345678U` 种子 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 76，`arm-none-eabi-size`：text 28544，data 9，bss 136812，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证约 900000 次乘加的实际延迟与四舍五入打印在真实 F429 上的硬件行为。
