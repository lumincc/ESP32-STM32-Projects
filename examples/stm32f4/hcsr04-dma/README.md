# hcsr04-dma — STM32F407 HC-SR04 DMA-buffered ranging

## 目的

Measure HC-SR04 distance with TIM2 both-edge input capture,
buffer pulse durations in a DMA-managed ring buffer, and
report the average of 8 samples. Distinct from `hcsr04`,
which prints each single measurement immediately.

## 原理

PA1 is the trigger (10 ms high pulse) and PA0 is the echo
input on TIM2 CH1 (`GPIO_AF1_TIM2`, both-edge input capture,
prescaler 83 = 1 MHz tick, 32-bit period). `HAL_TIM_IC_
CaptureCallback` records rising/falling counter values;
the pulse width is `falling - rising` microseconds. Each
duration is moved into `sample_buffer[8]` through DMA1
Stream2 (channel 5, peripheral-to-memory, circular, word
alignment) via `store_sample()`, which programs the stream
registers directly. When the ring wraps, the firmware
averages the 8 durations and prints `avg_mm=` (duration
times 343/2000) and `avg_us=`. Measurements repeat every
200 ms. Results print over USART2 (PA2/PA3, 115200 8N1).
Independent rewrite; no reference implementation was
copied.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| HC-SR04 Trig | PA1 | Trigger output |
| HC-SR04 Echo | PA0 | TIM2 CH1 input capture |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `hcsr04-dma ready`, then every
8 successful echoes prints `avg_mm=NNNNNN` and
`avg_us=NNNNNN`. A missing echo prints `no echo`.

## 构建

```sh
cmake -S examples/stm32f4/hcsr04-dma -B build/hcsr04-dma \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/hcsr04-dma
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with an
HC-SR04 module on PA1/PA0 and check the averaged readings on
USART2 (PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 38). Hardware INCONCLUSIVE — HC-SR04
availability was not confirmed and flashing/reading were
not run.

## 深度文档（Round 47）

### 原理

`hcsr04-dma` 用 TIM2 输入捕获测 HC-SR04 回波脉冲宽度，再把
每次测得的脉冲时长经 DMA 存入 8 元素环形缓冲，满 8 个样本
后取平均并换算距离。PA1 发出 10 ms 触发脉冲，PA0（TIM2 CH1，
双边沿捕获）记录上升沿与下降沿计数，`HAL_TIM_IC_CaptureCallback`
按当前引脚电平区分上升/下降沿并置 `pulse_done`。`store_sample`
直接编程 DMA1 Stream2 寄存器（`PAR` 指向局部变量地址，
`M0AR` 指向 `sample_buffer[sample_index]`，`NDTR = 1`），
由 DMA 把一个 word 搬入环形缓冲；`sample_index` 归零时置
`sample_ready`，主循环打印 `avg_mm`（`avg_us * 343 / 2000`，
声速 343 m/s、往返距离取一半）与 `avg_us`。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| Trig | PA1 | `GPIO_MODE_OUTPUT_PP`，10 ms 高脉冲 |
| Echo | PA0 (`GPIO_AF1_TIM2`) | TIM2 CH1，双边沿输入捕获 |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | HC-SR04 超声波模块 | 测距 2 cm–4 m |

定时器参数：`TIM2` 预分频 83（1 MHz 计数，即 1 µs 分辨率），
周期 `0xFFFFFFFF`（自由运行不溢出），`TIM_ICPOLARITY_BOTHEDGE`。
DMA 参数（`stm32f4xx_hal_msp.c`）：DMA1 Stream2、通道 5
（TIM2 CH1）、外设→内存、word 对齐、`DMA_CIRCULAR`、
优先级 HIGH。

### 关键参数与调优

- 1 µs 计数分辨率：`Period = 0xFFFFFFFF` 让计数器自由运行，
  脉冲时长直接等于上升/下降沿计数差；若改用较小的周期，
  必须处理计数器回绕。
- DMA 环形缓冲的“源”是局部变量 `duration_us` 的地址：
  `store_sample` 在 DMA 使能后立即返回，DMA 搬运期间
  `duration_us` 的栈帧仍有效（函数未返回）；但下一次调用
  前必须等 DMA 完成，否则新 `PAR` 会覆盖正在搬运的传输。
  本例靠主循环的 200 ms 间隔保证完成。
- 等待上限 50 × 10 ms = 500 ms：无回波时打印 `no echo`；
  增大上限只会让无回波场景等待更久，正常回波 < 30 ms。
- 平均 8 个样本：`sample_ready` 在 `sample_index` 归零时置位，
  即每 8 次有效测量打印一次；样本不足 8 个时不打印，
  上电初期无输出属正常。
- 距离换算 `avg_us * 343 / 2000`：343 m/s × 时间 / 2（往返）；
  温度变化时声速漂移约 0.17%/°C，高精度场景需温度补偿。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready` 后每 8 次有效测量打印一次
`avg_mm=` 与 `avg_us=`；无回波时打印 `no echo`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 恒 `no echo` | 回波未捕获或超时 | 检查 PA0 接线与模块供电 |
| 距离恒定不变 | DMA 搬运未完成 | 检查 `store_sample` 的 DMA 寄存器编程 |
| 数值跳变 | 样本不足或回波噪声 | 等满 8 个样本后再看平均值 |
| 距离偏差大 | 声速/换算错误 | 核对 `* 343 / 2000` 与温度补偿 |
| 上电初期无输出 | 样本未满 8 个 | 等待 8 次测量后打印 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 HC-SR04 验证。

## 深度文档（Round 48）

### 原理

本页复盘捕获与 DMA 的协作细节：`HAL_TIM_IC_CaptureCallback`
按当前 PA0 电平区分边沿——读到高电平记为 `rising_capture`，
读到低电平记为 `falling_capture` 并置 `pulse_done`。这种
“用引脚电平判边沿”的做法依赖双边沿捕获在边沿时刻触发，
HAL 回调执行时引脚状态尚未翻转回原态；若回调延迟超过
脉冲宽度，判定会错位。`store_sample` 不走 HAL DMA API，
而是直接写 `DMA1_Stream2->CR/PAR/M0AR/NDTR`：先清 EN 位
停流，再写源/目的/长度，最后置 EN 位启动一次单 word 搬运。
这种直写方式绕过 `dma_rx` 句柄（声明了但未使用），MSP 里
的 `HAL_DMA_Init` 只是预置流配置，实际搬运完全由寄存器
编程控制。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| Trig | PA1 | `GPIO_MODE_OUTPUT_PP`，10 ms 高脉冲 |
| Echo | PA0 (`GPIO_AF1_TIM2`) | TIM2 CH1，双边沿输入捕获 |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | HC-SR04 超声波模块 | 测距 2 cm–4 m |

捕获参数：`TIM_ICPOLARITY_BOTHEDGE`、`TIM_ICPSC_DIV1`、
`ICFilter = 0`；DMA1 Stream2 通道 5、word 对齐、
`DMA_CIRCULAR`（配置层面）。

### 关键参数与调优

- `DMA_CIRCULAR` 与单次搬运的矛盾：MSP 把 DMA1 Stream2
  配为循环模式，但 `store_sample` 每次只写 `NDTR = 1`
  并重新编程 `M0AR`，实际行为是单次搬运；循环模式在这里
  只是配置残留。若改用 HAL 循环 DMA，应让 `M0AR` 指向
  整个 `sample_buffer` 并让 DMA 自行回绕。
- `dma_rx` 句柄未使用：`static DMA_HandleTypeDef dma_rx;`
  声明后从未初始化或调用，真正的配置在 MSP 的局部
  `dma_sample` 里。清理时应删除未用句柄或改用 HAL API
  统一编程，避免两套配置并存。
- 边沿判定的时序窗口：回调里 `HAL_GPIO_ReadPin` 读到的
  是边沿触发后约几十纳秒的电平；极短脉冲（< 1 µs）下
  判定不可靠，本例 1 µs 计数分辨率已足够 HC-SR04。
- `falling_capture > rising_capture` 的校验：计数器自由
  运行不回绕，正常情况下下降沿计数恒大于上升沿；校验
  失败说明捕获错位或上一次的 `pulse_done` 残留。
- `trigger_pulse` 清零捕获变量：每次触发前重置
  `pulse_done` / `rising_capture` / `falling_capture`，
  防止上一轮残留值被误判为新脉冲。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready` 后每 8 次有效测量打印一次
`avg_mm=` 与 `avg_us=`；无回波时打印 `no echo`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 边沿判定错位 | 回调延迟超过脉冲宽度 | 缩短回调路径，检查中断优先级 |
| 样本不更新 | DMA 直写寄存器错误 | 核对 `CR/PAR/M0AR/NDTR` 编程顺序 |
| `falling < rising` | 捕获错位或残留值 | 检查 `trigger_pulse` 的清零逻辑 |
| DMA 配置无效 | `dma_rx` 句柄未用 | 确认 MSP 的 `dma_sample` 已初始化 |
| 循环模式异常 | `NDTR` 与 `M0AR` 重新编程 | 改用 HAL 循环 DMA 或保持单次搬运 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 HC-SR04 验证。

## 深度文档（Round 49）

### 原理

本页分析测量流水线与采样节奏：主循环每次先发 10 ms
触发脉冲，等待 `pulse_done`（上限 50 × 10 ms = 500 ms），
成功时把 `falling_capture - rising_capture` 存入环形
缓冲，满 8 个样本后打印平均值；失败打印 `no echo`。
每轮间隔 200 ms，8 个样本约 1.6 s 打印一次。`pulse_done`
/ `rising_capture` / `falling_capture` 都在 `trigger_pulse`
里清零，保证每轮从干净状态开始。`store_sample` 直接写
DMA1 Stream2 寄存器做单次搬运，`sample_index` 归零时
置 `sample_ready`。`average_duration` 对 8 个样本求和
平均，`avg_mm = avg_us * 343 / 2000` 换算距离——343 m/s
的声速假设室温 20 °C，温度漂移会直接影响距离精度。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| Trig | PA1 | `GPIO_MODE_OUTPUT_PP`，10 ms 高脉冲 |
| Echo | PA0 (`GPIO_AF1_TIM2`) | TIM2 CH1，双边沿输入捕获 |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | HC-SR04 超声波模块 | 测距 2 cm–4 m |

捕获参数：`TIM_ICPOLARITY_BOTHEDGE`、`TIM_ICPSC_DIV1`、
`ICFilter = 0`；DMA1 Stream2 通道 5、word 对齐。

### 关键参数与调优

- 等待上限 500 ms 与无回波场景：正常回波 < 30 ms，
  500 ms 上限只在传感器故障或遮挡时生效；增大上限
  只会让无回波场景等待更久，正常测量不受影响。
- 样本数 8 与打印节奏：`sample_ready` 在 `sample_index`
  归零时置位，即每 8 次有效测量打印一次；上电初期
  前 7 次测量无输出属正常，调试时应等待约 1.6 s。
- `falling_capture > rising_capture` 的校验：计数器自由
  运行不回绕，正常情况下下降沿计数恒大于上升沿；校验
  失败说明捕获错位或 `pulse_done` 残留，应检查
  `trigger_pulse` 的清零逻辑。
- 声速温度补偿缺失：343 m/s 对应 20 °C，温度每变
  1 °C 声速约变 0.17%；高精度场景需读取温度并修正
  换算系数，或改用 `avg_us` 原始值上层计算。
- `ICFilter = 0` 的噪声敏感性：双边沿捕获无数字滤波，
  Echo 线上的毛刺会产生虚假捕获；实测噪声大时应设
  `ICFilter` 为 4–8 个采样周期滤波。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready` 后每 8 次有效测量打印一次
`avg_mm=` 与 `avg_us=`；无回波时打印 `no echo`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 恒 `no echo` | 回波未捕获或超时 | 检查 PA0 接线与模块供电 |
| 上电初期无输出 | 样本未满 8 个 | 等待约 1.6 s 后打印 |
| 距离偏差大 | 声速/换算错误 | 核对 `* 343 / 2000` 与温度补偿 |
| 数值跳变 | 样本不足或回波噪声 | 等满 8 个样本，设 `ICFilter` |
| `falling < rising` | 捕获错位或残留值 | 检查 `trigger_pulse` 的清零逻辑 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 HC-SR04 验证。

## 深度文档（Round 50）

本页复盘捕获的计数模型与样本统计：TIM2 以 1 µs
自由运行，脉宽取两次捕获值的差，8 个样本平均
后才换算距离。

### 原理

`echo_init` 把 TIM2 预分频设为 83，84 MHz 除以 84
后计数频率为 1 MHz，即 1 个计数等于 1 µs。周期
设为 `0xFFFFFFFFU`，计数器约 71 分钟才回绕一次。
PA0 配置为 `GPIO_AF1_TIM2` 的 CH1 输入捕获，
`TIM_ICPOLARITY_BOTHEDGE` 双边沿中断。
`HAL_TIM_IC_CaptureCallback` 按 PA0 当前电平
区分边沿：高电平记 `rising_capture`，低电平
记 `falling_capture` 并置 `pulse_done`。

主循环 `trigger_pulse` 后等待 `pulse_done`，
最多 50 次 `HAL_Delay(10)`，即约 500 ms。只有
`falling_capture > rising_capture` 才计算
`duration_us`，该校验直接比较计数，不做回绕
减法；回绕或错位都会打印 `no echo`。有效脉宽
经 `store_sample` 存入 `sample_buffer`，
`sample_index` 按 `SAMPLE_COUNT` 取模递增，
归零时置 `sample_ready`。凑满 8 个样本后
`average_duration` 求和除以 8，再用
`(avg_us * 343U) / 2000U` 换算毫米。

`store_sample` 直接编程 DMA1 Stream2：清
`DMA_SxCR_EN`，写 `PAR`、`M0AR` 与 `NDTR = 1U`，
再置 `EN` 搬一个 word。MSP 已把该流初始化为
通道 5、循环模式、字对齐。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 输出推挽，空闲低电平 |
| PA0 | HC-SR04 Echo | AF1_TIM2，CH1 双边沿捕获 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 捕获计数器 | 预分频 83，周期 `0xFFFFFFFF` |
| DMA1 Stream2 | 样本搬运 | 通道 5，字对齐，`NDTR = 1` |

### 关键参数与调优

- 预分频 83 给出 1 µs 分辨率，周期取最大值让
  计数器近乎自由运行。缩短周期会让计数提前
  回绕，`falling > rising` 随之失效。
- `average_duration` 对 8 个样本求和取平均，
  单个异常脉宽按 1/8 权重进入结果；中位数
  需要先排序，当前代码没有该步骤。
- 触发脉冲高电平持续 10 ms，末尾还有
  `HAL_Delay(200)`，实际周期约 210 ms 以上。
  缩短末尾延时前先确认模块的最小测量间隔。
### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效测量打印
一次 `avg_mm=` 与 `avg_us=`；无回波时打印
`no echo`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 恒 `no echo` | 超时或 `falling <= rising` | 检查 PA0 接线，核对预分频与周期 |
| 距离被单个噪声拉偏 | 平均对异常值敏感 | 改用中位数或先剔除异常样本 |
| 计数回绕后无输出 | 周期缩短导致回绕 | 保持周期为 `0xFFFFFFFF` |
| 样本写入错位 | `sample_index` 递增与 DMA 搬运竞态 | 确认 `store_sample` 在置 `EN` 后再递增索引 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 HC-SR04 验证 1 µs 捕获分辨率与 8 样本平均。

## 深度文档（Round 51）

本页推导距离公式并盘点误差来源：往返时间取一半，声速固定为 343 m/s，8 样本平均对异常值敏感，`ICFilter=0` 时任何毛刺都算边沿。

### 原理

距离换算是 `(avg_us * 343U) / 2000U`：单程距离等于声速乘以
脉宽再除以 2。343 m/s 等于 0.343 mm/µs，毫米数等于
`avg_us * 0.343 / 2`。整数除法截断小数，最大误差不足 1 mm。
TIM2 预分频 83 后计数频率为 1 MHz，1 个计数等于 1 µs，
脉宽分辨率约 ±1 µs，对应距离约 ±0.17 mm，远小于声速随
温度变化带来的系统误差。

声速近似 `331 + 0.6 * T`（T 为摄氏度）：20 °C 约 343 m/s，
与代码常量一致；0 °C 约 331 m/s，读数偏大约 3.5%；30 °C
约 349 m/s，读数偏小约 1.7%。代码把 343 写死，温度变化时
所有读数同向漂移，平均不会消除系统误差。8 个样本平均对
异常值权重为 1/8：七个 1000 µs 加一个 4000 µs，平均变为
1375 µs，距离被拉高 37.5%。`average_duration` 只求和除以
`SAMPLE_COUNT`，无中位数或剔除步骤。

触发脉冲持续 10 ms，等待 `pulse_done` 最多约 500 ms，末尾
再 `HAL_Delay(200)`，单次周期至少约 210 ms，远高于传感器
最小测量间隔；500 ms 上限对应约 85 m，只在无回波时耗满。
`ICFilter` 设为 0，PA0 无数字滤波，任何毛刺都算边沿；
回调按 PA0 电平区分上升沿与下降沿，下降沿置 `pulse_done`。
`falling_capture > rising_capture` 能拦住下降沿先于上升沿
与计数回绕，但拦不住只有下降沿毛刺时 `rising_capture`
仍为 0 的情况：`falling_capture > 0` 直接通过，脉宽被算成
`falling_capture - 0`，得到虚假大距离。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 输出推挽，空闲低电平 |
| PA0 | HC-SR04 Echo | AF1_TIM2，CH1 双边沿捕获 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 捕获计数器 | 预分频 83，周期 `0xFFFFFFFF` |
| DMA1 Stream2 | 样本搬运 | 通道 5，`NDTR = 1` |

### 关键参数与调优

- 声速常量 343 m/s 对应 20 °C。温度补偿按 `331 + 0.6 * T` 替换常量，补偿后仍需考虑湿度影响。
- 8 样本平均对单个异常值权重为 1/8。改用中位数需要先排序，当前代码没有该步骤；剔除偏差最大的样本也能降低毛刺影响。
- `ICFilter = 0` 关闭数字滤波。PA0 走线较长或电源噪声明显时，加大滤波采样数可减少假边沿，但会引入固定延迟并拉长脉宽。
- 等待上限 500 ms 远超量程对应的约 23 ms。缩短上限可让无回波周期更快进入下一轮，但要先确认量程边缘的回波延迟。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效测量打印一次 `avg_mm=` 与 `avg_us=`；无回波时打印 `no echo`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 距离随环境温度漂移 | 声速固定为 343 m/s | 按温度修正声速常量 |
| 单次毛刺拉偏 `avg_mm` | 8 样本平均无滤波，异常值权重 1/8 | 改用中位数或剔除异常样本 |
| 偶发超大距离 | 只有下降沿毛刺，`rising_capture` 为 0 仍通过校验 | 记录上升沿是否到达后再判定 |
| `ICFilter=0` 时频繁假边沿 | PA0 无数字滤波 | 适当加大 `ICFilter` 并复核脉宽偏差 |
| 恒 `no echo` | `falling <= rising` 或等待超时 | 检查 PA0 接线与捕获计数配置 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 HC-SR04 验证声速温度漂移、平均敏感性与下降沿毛刺。

## 深度文档（Round 52）

### 原理

本页讲触发时序与传感器周期。`trigger_pulse` 把 PA1
置高，`HAL_Delay(10)` 后复位，触发脉冲宽约 10 ms。
HC-SR04 推荐触发脉冲至少 10 µs，10 ms 超出下限
约 1000 倍，传感器同样接受；代价是每轮至少多花
10 ms，且脉冲期间 PA0 上任何边沿都会被
`trigger_pulse` 末尾的清零丢弃。主循环等待
`pulse_done` 最多 `50` 次 `HAL_Delay(10)`，约
500 ms，之后再 `HAL_Delay(200)`，单轮至少约
210 ms。传感器一个完整测量周期约 60 ms，本例
节拍远高于该下限，正常情况下上一轮回波已结束。

代码没有在下一轮触发前检查上一轮回波是否真正
结束。`HAL_Delay(200)` 只是定时等待，不看
`pulse_done`。若回波仍为高电平时触发，上升沿
已在上一轮或清零中丢失，回调只会在下降沿时
置 `pulse_done`，`rising_capture` 仍为 0，主循环
`falling_capture > rising_capture` 仍通过，脉宽
被算成 `falling_capture - 0`，得到虚假的大距离。
双边沿捕获靠 `HAL_TIM_IC_CaptureCallback` 读
PA0 电平区分上升沿与下降沿，下降沿才置
`pulse_done`；上升沿必须先于下降沿到达，脉宽
才有意义。`store_sample` 每次把样本写入
`sample_buffer[sample_index]` 后自增取模 8，
`sample_index` 回到 0 才置 `sample_ready`，主
循环只在满 8 个样本后打印 `avg_mm=` 与 `avg_us=`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 输出推挽，空闲低电平 |
| PA0 | HC-SR04 Echo | AF1_TIM2，CH1 双边沿捕获 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 捕获计数器 | 预分频 83，周期 `0xFFFFFFFF` |
| DMA1 Stream2 | 样本搬运 | 通道 5，`NDTR = 1` |

### 关键参数与调优

- 触发脉冲 10 ms 远超 10 µs 下限。缩短到 100 µs
  级别可省每轮约 10 ms，但要确认 `HAL_Delay`
  的 1 ms 分辨率无法表达该宽度，需改用微秒延时。
- 200 ms 末尾延时加 500 ms 等待上限，单轮最长
  约 710 ms。缩短等待上限可加快无回波恢复，
  但要保留量程边缘回波的到达时间。
- `sample_ready` 只在第 8 个样本写入后置位。
  打印频率固定为每 8 次有效测量一次，样本不足
  8 个时 `sample_buffer` 初始内容不参与打印。
- 上升沿丢失时 `falling > rising` 仍通过。触发
  前应确认上一轮 `pulse_done` 已消费且 PA0 已
  回低，再开始下一轮。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效测量
打印一次 `avg_mm=` 与 `avg_us=`；无回波时打印
`no echo`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 偶发超大距离 | 上一轮回波仍高，上升沿丢失，`rising_capture` 为 0 | 触发前检查 PA0 已回低且上一轮已消费 |
| 恒 `no echo` | 等待 500 ms 内无下降沿，或 `falling <= rising` | 检查 PA1 触发脉冲与 PA0 接线 |
| 打印间隔忽长忽短 | `sample_ready` 只在满 8 个样本后置位 | 按 8 次测量一组理解打印节奏 |
| 触发后第一轮无数据 | `trigger_pulse` 末尾清零丢弃脉冲期间边沿 | 触发脉冲期间不依赖捕获结果 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 HC-SR04 验证 10 ms 触发脉冲、60 ms 传感器周期与回波残留时的边沿丢失。

## 深度文档（Round 53）

### 原理

本页讲 DMA 环形缓冲的实际搬运方式。
`HAL_TIM_MspInit` 把 `dma_sample` 绑定到
DMA1 Stream2、通道 5（TIM2 CH1），方向为
外设到内存，字对齐，`Mode` 为 `DMA_CIRCULAR`，
并存入 `tim->hdma[TIM_DMA_ID_CC1]`。这份配置
只决定流与通道的归属。真正的样本写入在
`store_sample` 里直接操作寄存器：先清
`DMA_SxCR_EN`，再把 `PAR` 指向栈上的
`duration_us`、`M0AR` 指向
`sample_buffer[sample_index]`、`NDTR` 设为 1，
最后重新使能。每次调用只搬一个字，源地址
是主循环算好的脉宽值，不是定时器的捕获
寄存器。

因此 MSP 中的 `DMA_CIRCULAR` 不是
`store_sample` 的工作模式。循环模式若由 DMA
请求驱动，会自动在缓冲末尾回卷；本例的回卷
由 CPU 完成，`sample_index = (sample_index + 1U)
% SAMPLE_COUNT`，`SAMPLE_COUNT` 为 8。
`sample_ready` 只在 `sample_index` 回到 0
时置 1，主循环据此才调用 `average_duration`
对满 8 个样本求平均并打印。`NDTR = 1` 的
单字搬运也意味着没有 DMA 完成中断参与：
`store_sample` 不等传输完成标志，依靠主
循环后续 200 ms 延时让单字搬运先于下一次
写入完成。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 输出推挽，空闲低电平 |
| PA0 | HC-SR04 Echo | AF1_TIM2，CH1 双边沿捕获 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| DMA1 Stream2 | 样本搬运 | 通道 5，字对齐，`NDTR = 1` 单字 |
| TIM2 | 捕获计数器 | 预分频 83，周期 `0xFFFFFFFF` |

### 关键参数与调优

- `sample_index` 按模 8 递增，`sample_ready`
  只在回卷到 0 时置位。少于 8 次有效测量
  时 `average_duration` 不被调用，缓冲初值
  不参与任何打印。
- `store_sample` 的源地址是栈变量
  `duration_us`。下一次调用前必须保证上一次
  单字搬运已完成，否则 `PAR` 指向的栈内容
  可能被覆盖。
- MSP 的 `DMA_CIRCULAR` 与 `MemInc` 使能
  保留在流配置中，但每次 `NDTR = 1` 重编程
  使实际行为为单字定向写入。改用定时器
  捕获 DMA 时，`PAR` 须指向捕获寄存器而非
  栈变量。
- `sample_ready` 在主循环消费后清 0。多个
  样本在一次消费前到达时，只剩回卷那一次
  置位，中间样本不产生额外打印。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效
测量打印一次 `avg_mm=` 与 `avg_us=`；无回波
时打印 `no echo`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 长期不打印平均值 | 有效测量不足 8 次，`sample_ready` 未回卷 | 确认每次回波都通过 `falling_capture > rising_capture` |
| 平均值偶发偏小 | `NDTR = 1` 搬运未完成即被下一次 `PAR` 重写 | 在 `store_sample` 返回前等待 DMA 传输完成 |
| 样本槽位错乱 | `sample_index` 未按模 8 回卷，`M0AR` 越界 | 检查 `(sample_index + 1U) % SAMPLE_COUNT` |
| 以为 DMA 自动环形写入 | MSP 的 `DMA_CIRCULAR` 未被 `store_sample` 使用 | 按寄存器重编程理解：每次单字、CPU 定槽位 |

硬件行为 INCONCLUSIVE：未烧录、未验证 DMA1 Stream2 单字重编程搬运、回卷置位与 `DMA_CIRCULAR` 配置未参与实际写入的硬件行为。

## 深度文档（Round 54）

### 原理

本页讲捕获回调的边沿分类。`echo_init` 把 TIM2
通道 1 设为 `TIM_ICPOLARITY_BOTHEDGE`，
`ICPrescaler` 为 `TIM_ICPSC_DIV1`，`ICFilter`
为 0，上升沿与下降沿都会触发捕获中断。
`HAL_TIM_IC_CaptureCallback` 先用
`HAL_TIM_ReadCapturedValue` 读出捕获值 `now`，
再用 `HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0)`
判断引脚当前电平：高电平记为 `rising_capture`，
低电平记为 `falling_capture` 并置 `pulse_done = 1U`。
`pulse_done` 只在下降沿分支置位，上升沿分支
不触碰它。主循环据此等待 `pulse_done`，再用
`falling_capture - rising_capture` 算脉宽。

读引脚电平之所以能分类，是因为中断在边沿后
尽快进入，Echo 脉宽通常远大于中断延迟，引脚
在回调执行时仍保持触发边沿后的电平。分类
没有状态机，不记录上一条边沿，也不检查下降沿
之前是否已有上升沿。`trigger_pulse` 在 Trig
高电平保持 10 ms 后拉低，随后才清
`pulse_done`、`rising_capture` 与
`falling_capture`。若回波在 Trig 释放前就被
捕获，这次清零会抹掉已捕获的边沿。

TIM2 预分频 83 使计数频率为 1 MHz，1 个计数
对应 1 us，周期为 `0xFFFFFFFF`，计数器在溢出
前覆盖约 4295 s。`ICFilter = 0` 表示不做数字
滤波，Echo 线上的毛刺边沿同样进入捕获。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 输出推挽，空闲低电平，脉冲 10 ms |
| PA0 | HC-SR04 Echo | AF1_TIM2，CH1 双边沿捕获，`ICFilter = 0` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 | 捕获计数器 | 预分频 83，周期 `0xFFFFFFFF`，1 us / 计数 |

### 关键参数与调优

- 分类依赖回调进入时引脚电平未变。脉宽接近
  中断延迟时，上升沿可能在回调执行前已结束，
  读到低电平后被误记为下降沿。缩短脉宽下限
  前先测中断延迟。
- `trigger_pulse` 的清零放在 Trig 拉低之后。
  把清零移到 Trig 拉高之前可避免 Trig 期间的
  捕获被抹掉，但要确认上一轮 `pulse_done` 已
  被主循环消费。
- `ICFilter = 0` 让毛刺直接触发捕获。出现
  零散假脉宽时，先加滤波再改分类逻辑，滤波
  系数按 1 us 计数粒度取值。
- 下降沿先于上升沿时 `pulse_done` 仍会置位。
  主循环的 `falling_capture > rising_capture`
  检查挡住多数错序，但上升沿为 0 的首轮仍
  可能通过该检查。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效测量
打印一次 `avg_mm=` 与 `avg_us=`；无回波时打印
`no echo`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 脉宽恒为接近计数器最大值 | 上升沿被误记为下降沿，`rising_capture` 仍为 0 | 检查回调读引脚的时序，或改用边沿状态机分类 |
| 偶发 `no echo` 但回波存在 | Trig 期间的捕获被 `trigger_pulse` 之后清零抹掉 | 把清零移到 Trig 拉高之前 |
| 脉宽跳变出现零散小值 | `ICFilter = 0`，毛刺边沿进入捕获并置 `pulse_done` | 增大 `ICFilter`，按 1 us 粒度设置 |
| 只有下降沿无上升沿 | 回调进入时引脚已回到低电平 | 缩短中断延迟，或改用双通道分边沿捕获 |

硬件行为 INCONCLUSIVE：未烧录、未验证双边沿捕获回调读引脚电平分类、Trig 期间捕获被清零与 `ICFilter = 0` 毛刺响应的硬件行为。

## 深度文档（Round 55）

### 原理

本页讲 `store_sample` 的寄存器编程顺序。
函数以 `DMA1_Stream2->CR &= ~DMA_SxCR_EN`
开场，先关断流，再依次写入
`DMA1_Stream2->PAR = (uint32_t)&duration_us`、
`DMA1_Stream2->M0AR = (uint32_t)
&sample_buffer[sample_index]` 与
`DMA1_Stream2->NDTR = 1U`，最后以
`DMA1_Stream2->CR |= DMA_SxCR_EN` 使能。
关断在前、使能在后，保证地址与计数在
流启动之前全部就位；`NDTR` 为 1，流只
搬一个 32 位字，字宽与 `HAL_TIM_MspInit`
里配置的 `DMA_PDATAALIGN_WORD` 与
`DMA_MDATAALIGN_WORD` 一致。`PAR` 指向
`store_sample` 参数 `duration_us` 的地址，
即函数栈帧内的参数副本，值由调用时
`main` 的局部变量复制进来。`M0AR` 指向
环形缓冲当前槽位，搬运完成后函数才执行
`sample_index = (sample_index + 1U) %
SAMPLE_COUNT`，索引取模后归零时才置
`sample_ready = 1U`。主循环只在
`sample_ready` 置位后调用
`average_duration` 求 8 个样本的均值，
再换算 `avg_mm = (avg_us * 343U) / 2000U`。

`PAR` 指向栈局部而非捕获寄存器，是因为
源数据是软件算出的脉宽差
`falling_capture - rising_capture`，只存在
于 `main` 的局部变量与参数副本里。DMA
启动后函数立即返回，没有等待传输完成
标志，参数栈槽位的有效期依赖于 DMA
在栈帧被复用前搬完这一个字。
`HAL_TIM_MspInit` 把 `DMA1_Stream2` 配为
通道 5、`DMA_PERIPH_TO_MEMORY`、
`DMA_CIRCULAR` 并挂到
`tim->hdma[TIM_DMA_ID_CC1]`，逐次关断
与重编程把它收敛为每次一字的单次搬运。
若在 `PAR`、`M0AR`、`NDTR` 写完前就置
`EN`，流会用上一轮残留的地址与计数
启动，搬运可能把旧值写进当前槽位，
`sample_index` 仍照常递增，环满时
`sample_ready` 仍照常置位，均值静默混入
错误样本。关断也是无条件的，函数不
检查流是否仍在传输上一字。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 输出推挽，空闲低电平，`trigger_pulse` 高 10 ms |
| PA0 | HC-SR04 Echo | AF1_TIM2，CH1 双边沿捕获，`TIM_ICPOLARITY_BOTHEDGE` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| DMA1 Stream2 | 样本搬运 | 通道 5，字对齐，`store_sample` 逐次关断后重写 `PAR` / `M0AR` / `NDTR` |
| TIM2 | 捕获计数器 | 预分频 83，周期 `0xFFFFFFFF`，1 us / 计数 |

### 关键参数与调优

- 寄存器顺序固定为关断、`PAR`、`M0AR`、
  `NDTR`、使能。任何重排都会让流在
  地址或计数未就位时启动，`NDTR` 保持
  1 与字对齐配置配套。
- `sample_index` 的递增放在 `M0AR` 编程
  之后。提前递增会让第一个样本写进
  索引 1，环满判定也会整体错位一位。
- `sample_ready` 只在索引取模归零时
  置位，对应 8 个样本集满。主循环消费
  后立即清 0，下一轮从索引 0 重新积累。
- `PAR` 指向参数副本，函数返回后栈槽
  位即不再受保护。需要更稳妥的源地址
  时，把脉宽存入文件作用域变量再编程
  `PAR`，并等待传输完成再返回。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效
测量打印一次 `avg_mm=` 与 `avg_us=`；
无回波时打印 `no echo`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 样本值重复上一轮 | `EN` 在 `PAR` / `M0AR` 写完前置位，流用了残留地址 | 保持关断、编程、使能的顺序 |
| 样本出现 0 或陈旧值 | 参数栈槽位在 DMA 搬完前被复用 | 把脉宽存入静态变量再编程 `PAR` |
| 均值混入错误样本但 `sample_ready` 正常 | `sample_index` 照常递增，搬运错误未被任何标志报告 | 核对 `NDTR = 1` 与字对齐配置 |
| 只有首个样本正确，其余写错槽位 | `sample_index` 递增提前到 `M0AR` 编程之前 | 把递增放回编程之后 |

硬件行为 INCONCLUSIVE：未烧录、未验证 `store_sample` 关断后重写 `PAR` / `M0AR` / `NDTR` 再使能的单字搬运、参数栈地址在函数返回后仍被 DMA 读取的硬件行为。

## 深度文档（Round 56）

### 原理

本页讲 `average_duration` 与
`sample_ready` 的门控。`store_sample`
把脉宽写进 `sample_buffer[sample_index]`，
随后执行
`sample_index = (sample_index + 1U) % SAMPLE_COUNT`；
`SAMPLE_COUNT` 为 8，只有索引取模
归零时才把 `sample_ready` 置为 1。
主循环在 `pulse_done` 且
`falling_capture > rising_capture` 时
先存样本，再检查 `sample_ready`；
为真时先清 0，调用
`average_duration` 求和
`sample_buffer[8]` 后除以 8，得到
`avg_us`，再按
`avg_mm = (uint16_t)((avg_us * 343U) / 2000U)`
换算距离。343 表示声速 343 m/s，
除以 2000 把往返微秒换成毫米。
前 7 次有效测量只存样本不打印，
第 8 次归零才输出一组
`avg_mm=` 与 `avg_us=`，之后重新
从索引 0 积累。

无回波路径不进入存样本分支。
`trigger_pulse` 拉高 PA1 共 10 ms
后清 `pulse_done` 与两个捕获值，
主循环以 `HAL_Delay(10)` 最多等待
50 次（约 500 ms）。超时或
`falling_capture <= rising_capture` 时
打印 `no echo`，`store_sample` 不被
调用，`sample_index` 与
`sample_ready` 保持不变，未满的样本
集不会被污染。均值用整数除法，
`sum / SAMPLE_COUNT` 的余数直接
丢弃，`avg_mm` 的换算同样向下截断。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 输出推挽，空闲低电平，`trigger_pulse` 高 10 ms |
| PA0 | HC-SR04 Echo | AF1_TIM2，CH1 双边沿捕获，`TIM_ICPOLARITY_BOTHEDGE`，预分频 83 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| DMA1 Stream2 | 样本搬运 | 通道 5，字对齐，`store_sample` 逐次编程 `PAR` / `M0AR` / `NDTR` |
| 缓冲 | `sample_buffer[8]` | `sample_index` 取模递增，归零才置 `sample_ready` |

### 关键参数与调优

- `sample_ready` 的置位条件固定为
  索引归零。提前置位会让均值包含
  未写满的旧样本，延后置位会让
  打印周期超过 8 次测量。
- 消费时先清 `sample_ready` 再求
  均值。顺序颠倒会让同一次归零
  触发两次打印，`average_duration`
  也会重复计算同一组样本。
- 无回波等待上限为 `waited < 50U`
  次 `HAL_Delay(10)`。缩短上限会让
  远距离回波被误判为无回波，延长
  上限会拉长无回波时的循环周期。
- 每次循环末尾有 `HAL_Delay(200)`。
  打印周期约为 8 次测量加上等待与
  200 ms 间隔之和，不是固定 1 s。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次
有效测量打印一次 `avg_mm=` 与
`avg_us=`；无回波时打印 `no echo`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 前 7 次测量没有任何打印 | `sample_ready` 仅在索引归零时置位，前 7 次只存样本 | 等第 8 次有效测量，归零后才打印均值 |
| 同一组均值打印两次 | 消费时未先清 `sample_ready`，归零标志被重复检查 | 在 `average_duration` 之前清 0 |
| 无回波后均值跳变 | 无回波路径误调用了 `store_sample`，样本集混入无效值 | 保持 `no echo` 分支不存样本 |
| 均值比单次脉宽偏小 | `average_duration` 用整数除法截断余数，换算又向下取整 | 按截断误差评估，必要时保留余数再换算 |

硬件行为 INCONCLUSIVE：未烧录、未验证前 7 次有效测量不打印、第 8 次索引归零才置 `sample_ready` 输出均值、无回波路径跳过 `store_sample` 的硬件行为。

## 深度文档（Round 58）

### 原理

本页讲触发脉冲的收尾复位与回波捕获的生效条件。`trigger_pulse`先把 PA1拉高，`HAL_Delay(10)` 等待10毫秒，再把
PA1拉低，随后才依次清零`pulse_done`、`rising_capture`与`falling_capture`。清零放在拉低之后，
因此上一轮的捕获值在新脉冲发出后才被抹除，本轮等待看到的三个标志都是本次测量起点的状态。`HAL_Delay`
的单位是毫秒，触发高电平持续 10 毫秒，不是微秒。

捕获回调`HAL_TIM_IC_CaptureCallback`读取 `TIM_CHANNEL_1`的捕获值`now`：PA0为高电平时写入`rising_capture`，
为低电平时写入`falling_capture`并把`pulse_done` 置`1U`。上升沿本身不置`pulse_done`，只有下降沿才结束一次脉宽。
主循环在`trigger_pulse` 之后进入`while (!pulse_done && waited < 50U)`等待，每次`HAL_Delay(10)`后`waited++`，
上限是 50 次即约500 毫秒。

等待结束后的判定是 `pulse_done && falling_capture > rising_capture`。只有同时满足时才计算
`duration_us = falling_capture - rising_capture`并调用`store_sample`。`falling_capture`等于或小于
`rising_capture` 时即使`pulse_done`已置位，也走`no echo`分支，不存样本。`store_sample`只在有效脉宽成立时被调用
，无回波路径不会污染`sample_buffer`。每次循环末尾固定`HAL_Delay(200)`，等待与间隔都计入下一次测量的节奏。

`echo_init` 把 TIM2预分频设为 `83U`，周期设为`0xFFFFFFFFU`，通道1 用`TIM_ICPOLARITY_BOTHEDGE`双边沿捕获，
`ICPrescaler`为`TIM_ICPSC_DIV1`，`ICFilter` 为 `0U`，并以中断方式启动。捕获值是 32位计数值，
预分频后计数间隔对应 1 微秒量级，脉宽差即为微秒数。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 输出推挽，初始 `RESET`，脉冲高 10 毫秒 |
| PA0 | HC-SR04 Echo | AF1_TIM2，输入捕获，双边沿 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 CH1 | 脉宽捕获 | 预分频 `83U`，周期 `0xFFFFFFFFU`，中断 |
| DMA1 Stream2 | 样本搬运 | 通道 5，外设到内存，字对齐，循环模式 |

### 关键参数与调优

- 三个捕获标志的清零在 `trigger_pulse`的拉低之后。把清零移到拉高之前会让10毫秒脉冲期间的捕获被提前抹除。
- 等待上限 `waited < 50U`配合 `HAL_Delay(10)`约为 500毫秒。缩短上限会把远距离回波误判为无回波，
  延长上限会拉长无回波循环周期。
- `falling_capture > rising_capture`是严格大于。相等时按无效处理，`store_sample` 不被调用。
- 循环末尾的`HAL_Delay(200)`在有效与无效分支后都执行，两条路径的节奏只差等待时间，不差尾部间隔。
- 样本环形缓冲共`SAMPLE_COUNT` 即8 个 `uint32_t`，均值用整数除法`sum / SAMPLE_COUNT`。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效测量打印一次 `avg_mm=`与`avg_us=`；无回波时打印 `no echo`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 第一次等待就立即通过 | `pulse_done` 清零在拉低之后执行前，上一轮标志残留 | 保持清零在 `trigger_pulse` 的拉低之后 |
| `pulse_done` 置位却打印 `no echo` | `falling_capture` 未大于 `rising_capture`，严格大于判定不成立 | 检查双边沿捕获是否同时记录上升与下降沿 |
| 无回波后均值跳变 | 无回波路径误调用 `store_sample`，无效脉宽混入样本 | 只在 `falling > rising` 时存样本 |
| 等待远小于 500 毫秒就放弃 | `waited` 上限被改小，`HAL_Delay(10)` 步数不足 | 恢复 `waited < 50U` 的等待上限 |
| 触发高电平只有几微秒 | 把 `HAL_Delay(10)` 当作微秒延时理解 | `HAL_Delay` 单位是毫秒，代码写的是 10 毫秒 |

硬件行为 INCONCLUSIVE：未烧录、未验证 `trigger_pulse` 拉低后清零`pulse_done` / `rising_capture` /
`falling_capture`的顺序、50 次 10毫秒等待上限与 `falling_capture > rising_capture` 守卫下`store_sample`
只在有效脉宽时调用的硬件行为。

## 深度文档（Round 60）

### 原理

本页讲样本搬运的双重事实：MSP 配置了一路 DMA，但 `store_sample` 绕过
HAL 直接编程寄存器。`HAL_TIM_MspInit` 把 `DMA1_Stream2` 配成通道 5、
外设到内存、字对齐、`DMA_CIRCULAR`、优先级高，并绑定到
`tim->hdma[TIM_DMA_ID_CC1]`。`store_sample` 却不经过这个句柄：它先清
`DMA1_Stream2->CR` 的 `EN`，再写 `PAR = &duration_us`、`M0AR = &sample_buffer[sample_index]`、
`NDTR = 1U`，最后置 `EN`。每次只搬一个 `uint32_t`，源是栈上的局部
`duration_us`，目的由 `sample_index` 决定。`DMA_CIRCULAR` 与 `NDTR = 1U`
在这种逐次重编程方式下并不起循环作用，环形行为由 `sample_index`
每次 `(sample_index + 1U) % SAMPLE_COUNT` 自行推进。

就绪判定来自索引回绕而非 DMA 完成中断。`store_sample` 推进索引后，
若 `sample_index == 0U` 才置 `sample_ready = 1U`，即每存满 8 个样本
触发一次打印。代码没有 `HAL_DMA` 完成回调，`dma_rx` 句柄在 `main.c`
里声明后未被使用。`sample_buffer` 是文件作用域数组，初值未初始化，
前 8 次有效测量完成前不会打印均值。`average_duration` 对 8 个样本求
和后整数除以 `SAMPLE_COUNT`，`avg_mm = (avg_us * 343U) / 2000U`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 输出推挽，初始 `RESET`，脉冲高 10 毫秒 |
| PA0 | HC-SR04 Echo | AF1_TIM2，输入捕获，双边沿 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| TIM2 CH1 | 脉宽捕获 | 预分频 `83U`，周期 `0xFFFFFFFFU`，中断，优先级 2 |
| DMA1 Stream2 | 样本搬运 | 通道 5，外设到内存，字对齐，`DMA_CIRCULAR` |

### 关键参数与调优

- `SAMPLE_COUNT` 为 8。`sample_ready` 只在第 8 次存入后置位，前 7 次
  有效测量只填充缓冲，不打印。
- `store_sample` 的 `NDTR` 固定为 `1U`。改大只会让单次搬运多读栈上
  相邻内存，与 `sample_buffer` 的环形推进脱节。
- `PAR` 指向栈局部 `duration_us`。函数返回后该地址内容不再有效，
  搬运必须在 `store_sample` 返回前完成；没有完成回调可确认这一点。
- 触发高电平为 `HAL_Delay(10)` 的 10 毫秒，等待上限 `waited < 50U`
  约 500 毫秒，循环末尾 `HAL_Delay(200)`。`avg_mm` 用声速 343 m/s，
  往返取半除以 2000。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效测量打印一次 `avg_mm=` 与
`avg_us=`；无回波时打印 `no echo`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 前 7 次测量无任何输出 | `sample_ready` 只在索引回绕到 0 时置位 | 属于 8 样本凑满的设计，继续触发 |
| 均值混入上电垃圾值 | `sample_buffer` 初值未初始化就求均值 | 保持只在回绕后打印，勿提前调用 `average_duration` |
| 样本写入地址错位 | `store_sample` 的 `M0AR` 与 `sample_index` 不同步 | 核对 `M0AR = &sample_buffer[sample_index]` 与自增顺序 |
| DMA 未搬运样本 | `DMA1_Stream2` 的 `EN` 清置顺序被改动 | 保持先清 `EN`、写 `PAR`/`M0AR`/`NDTR`、再置 `EN` |
| 等待远小于 500 毫秒就放弃 | `waited` 上限被改小，`HAL_Delay(10)` 步数不足 | 恢复 `waited < 50U` 的等待上限 |

构建 VERIFIED（Round 38）。硬件行为 INCONCLUSIVE：未烧录、未验证
`store_sample` 直接编程 `DMA1_Stream2` 寄存器搬运单个 `uint32_t` 的
时序、`sample_ready` 由索引回绕而非 DMA 完成中断置位的硬件行为、
以及 `DMA_CIRCULAR` 配置在逐次重编程下的实际效果。

## 深度文档（Round 61）

### 原理

本页讲捕获启动顺序与触发清标志时序。`main` 先 `HAL_Init()`、
`uart_init()`、`trigger_init()`、`echo_init()`，之后才打印
`hcsr04-dma ready`。`echo_init` 在初始化里就调
`HAL_TIM_IC_Start_IT(&tim_handle, TIM_CHANNEL_1)` 并使能
`TIM2_IRQn` 优先级 2，捕获在第一次 `trigger_pulse()` 之前
已经武装。`HAL_TIM_IC_CaptureCallback` 按 PA0 当前电平分类：
高电平记 `rising_capture`，低电平记 `falling_capture` 并置
`pulse_done = 1U`。

`trigger_pulse` 的收尾顺序是关键：先拉高 PA1，`HAL_Delay(10)`
等 10 毫秒，再拉低 PA1，然后才清 `pulse_done`、`rising_capture`
与 `falling_capture`。触发高电平期间到达的边沿会被这次清零
丢弃，主循环只认拉低之后捕获到的上升沿与下降沿。等待循环
`while (!pulse_done && waited < 50U)` 每轮 `HAL_Delay(10)`，
上限约 500 毫秒；超时或 `falling_capture <= rising_capture`
时打印 `no echo`。`main.c` 里声明的 `dma_rx` 句柄从未使用，
`HAL_TIM_MspInit` 里的 `dma_sample` 才是 MSP 侧的 DMA 句柄。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | `trigger_init` 配输出推挽，初始 `RESET` |
| PA0 | HC-SR04 Echo | `echo_init` 配 AF1_TIM2，输入捕获，双边沿 |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| TIM2 CH1 | 脉宽捕获 | `echo_init` 配预分频 `83U`、周期 `0xFFFFFFFFU`，中断优先级 2 |
| DMA1 Stream2 | 样本搬运 | `HAL_TIM_MspInit` 配通道 5，字对齐，`DMA_CIRCULAR` |

### 关键参数与调优

- 捕获在 `echo_init` 里启动，早于 `hcsr04-dma ready` 打印。
  把 `HAL_TIM_IC_Start_IT` 移到主循环里会让首次触发前无捕获。
- `trigger_pulse` 先拉低 PA1 再清标志。清标志放在拉高之前会
  让触发期间的边沿混入本次测量。
- 预分频 `83U` 假设 TIM2 时钟为 84 MHz，计数单位为 1 us。
  代码没有 `SystemClock_Config`，时钟改变时脉宽换算随之漂移。
- 等待上限 `waited < 50U` 乘以 `HAL_Delay(10)` 约 500 毫秒，
  循环末尾 `HAL_Delay(200)`，单轮周期至少约 210 毫秒。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效测量打印一次 `avg_mm=`
与 `avg_us=`；无回波时打印 `no echo`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 首次触发无任何捕获 | `HAL_TIM_IC_Start_IT` 在主循环里才执行 | 保持在 `echo_init` 里启动捕获 |
| 触发期间的回波被计入 | 清标志放在拉低 PA1 之前 | 保持先拉低再清 `pulse_done` 与两个捕获值 |
| 周期性 `no echo` | 等待上限 `waited < 50U` 太小，或回波晚于 500 毫秒 | 按传感器距离恢复 50 次 `HAL_Delay(10)` 的上限 |
| 脉宽换算偏离 1 us | 预分频 `83U` 的 84 MHz 假设与实际时钟不符 | 按实际 TIM2 时钟重新换算预分频 |
| `falling_capture` 小于 `rising_capture` | 计数回绕或边沿分类错位 | 检查 `Period` 为 `0xFFFFFFFFU` 的自由运行计数 |

构建 VERIFIED（Round 38）。硬件行为 INCONCLUSIVE：未烧录、未验证
`echo_init` 在首次触发前启动捕获的硬件行为、`trigger_pulse`
拉低 PA1 后才清标志的丢弃时序、预分频 `83U` 的 1 us 计数
假设在默认时钟下的实际脉宽、以及 `no echo` 上限的硬件行为。

## 深度文档（Round 62）

### 原理

本页讲边沿分类与脉宽守卫。`HAL_TIM_IC_CaptureCallback` 先读
`HAL_TIM_ReadCapturedValue(tim, TIM_CHANNEL_1)`，再用
`HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0)` 判断 PA0 当前电平：高电平记
`rising_capture`，低电平记 `falling_capture` 并置 `pulse_done = 1U`。
分类依据是中断到达时引脚的实时电平，而非捕获寄存器保存的边沿信息，
也没有上升沿先于下降沿的配对检查。主循环守卫是
`pulse_done && falling_capture > rising_capture`，通过时取差值
`duration_us = falling_capture - rising_capture`；否则打印 `no echo`。
TIM2 周期为 `0xFFFFFFFFU` 自由运行，回波跨越计数回绕时
`falling_capture < rising_capture`，守卫把这一次有效回波也判为无回波。
`average_duration` 对 8 个样本求和后整数除以 `SAMPLE_COUNT`，截断小数；
`avg_mm = (uint16_t)((avg_us * 343U) / 2000U)` 先以声速 343 m/s 换算
往返距离再截断，`print_u32` 固定输出 6 位零填充数字加换行。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | `trigger_init` 配输出推挽，初始 `RESET` |
| PA0 | HC-SR04 Echo | `echo_init` 配 AF1_TIM2，输入捕获，双边沿 |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| TIM2 CH1 | 脉宽捕获 | `echo_init` 配预分频 `83U`、周期 `0xFFFFFFFFU`，中断优先级 2 |
| DMA1 Stream2 | 样本搬运 | `HAL_TIM_MspInit` 配通道 5，字对齐，`DMA_CIRCULAR` |

### 关键参数与调优

- 预分频 `83U` 使计数单位为 1 us；触发高电平 `HAL_Delay(10)`，
  等待上限 `waited < 50U` 乘 `HAL_Delay(10)` 约 500 ms，
  循环末尾 `HAL_Delay(200)`。
- 均值窗口 `SAMPLE_COUNT` 为 8，`average_duration` 的整数除法向零
  截断；`avg_mm` 的 `(avg_us * 343U) / 2000U` 同样截断，距离显示
  恒不超过真实值。
- 捕获回调只用引脚电平分类，下降沿到达即置 `pulse_done`，不检查
  此前是否已有上升沿；上升沿缺失时 `rising_capture` 保持清零值。
- `print_u32` 固定 6 位，`avg_mm` 与 `avg_us` 都按 6 位零填充打印。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效测量打印一次 `avg_mm=`
与 `avg_us=`；无回波时打印 `no echo`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 偶发 `no echo` 但传感器有回波 | 回波跨越 `0xFFFFFFFFU` 回绕，`falling_capture < rising_capture` | 保持守卫语义，确认是否回绕而非无回波 |
| 只出现下降沿被计为完成 | 回调按当前电平分类，未检查上升沿配对 | 保持先上升后下降的触发时序，检查 PA0 波形 |
| `avg_mm` 恒比预期小 1 | `avg_us * 343U / 2000U` 整数截断 | 属于截断定义，比较时用 `avg_us` 复算 |
| 数字位数不足 6 位 | `print_u32` 改成按数值长度输出 | 恢复按 `100000U` 至 `1U` 逐位写出 |

构建 VERIFIED（Round 38）。硬件行为 INCONCLUSIVE：未烧录、未验证
按 PA0 当前电平分类上升与下降沿的硬件行为、计数回绕时守卫
`falling_capture > rising_capture` 的实际判定、以及 `avg_mm`
整数截断换算在真实回波下的硬件行为。

## 深度文档（Round 63）

### 原理

本页讲主循环的采样节拍与有效样本计数。每轮先 `trigger_pulse()`，
再以 `while (!pulse_done && waited < 50U)` 每轮 `HAL_Delay(10)`
等待回波，最多约 500 毫秒；`pulse_done` 置位且
`falling_capture > rising_capture` 时才计算 `duration_us` 并调
`store_sample`，否则打印 `no echo` 且不推进 `sample_index`。
`sample_ready` 只在 `sample_index` 回绕到 `0U` 时置位，`average_duration`
只在回绕后才求 8 个样本的均值并打印 `avg_mm=` 与 `avg_us=`；无回波
的轮次不占样本槽，凑满 8 个有效测量才打印一次。循环末尾
`HAL_Delay(200)`，单轮至少约 210 毫秒，触发速率与打印速率由
有效测量数决定而非触发数决定。`store_sample` 与均值打印之间
没有 DMA 完成等待，样本写入与回绕判定只靠 `sample_index`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | `trigger_init` 配输出推挽，初始 `RESET` |
| PA0 | HC-SR04 Echo | `echo_init` 配 AF1_TIM2，输入捕获，双边沿 |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| TIM2 CH1 | 脉宽捕获 | `echo_init` 配预分频 `83U`、周期 `0xFFFFFFFFU`，中断优先级 2 |
| DMA1 Stream2 | 样本搬运 | `HAL_TIM_MspInit` 配通道 5，字对齐，`DMA_CIRCULAR` |

### 关键参数与调优

- 等待上限 `waited < 50U` 乘 `HAL_Delay(10)` 约 500 毫秒，
  循环末尾 `HAL_Delay(200)`；远距离回波晚于上限时该轮判
  `no echo`。
- `SAMPLE_COUNT` 为 8，`sample_ready` 只在索引回绕时置位；
  前 7 次有效测量只填充 `sample_buffer`，不打印均值。
- 无回波轮次不调 `store_sample`，不推进索引；一批均值由
  8 次有效测量构成，与触发次数解耦。
- `avg_mm` 与 `avg_us` 只在回绕后各打印一次，`print_u32`
  固定 6 位零填充。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效测量打印一次 `avg_mm=`
与 `avg_us=`；无回波时打印 `no echo`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 触发多次仍无均值 | 有效测量不足 8 次，`sample_ready` 未置位 | 保持只在索引回绕后打印，继续触发 |
| `no echo` 频繁出现 | 回波晚于约 500 毫秒上限，或 `falling_capture <= rising_capture` | 恢复 `waited < 50U`，检查 PA0 波形 |
| 均值打印间隔不均匀 | 无回波轮次不占样本槽，有效测量数决定节拍 | 按有效测量数而非触发数判断打印节奏 |
| 均值混入旧样本 | 批次未凑满就求均值，`sample_buffer` 残留上轮值 | 保持 `sample_ready` 置位后才调 `average_duration` |

构建 VERIFIED（Round 38）。
硬件行为 INCONCLUSIVE：未烧录、未验证等待上限约 500 毫秒与循环末尾 `HAL_Delay(200)` 下的采样节拍、8 次有效测量才打印一次均值的硬件行为、以及无回波轮次不推进 `sample_index` 的硬件行为。

## 深度文档（Round 64）

### 原理

本页讲距离换算、触发时序与采样缓冲。回波脉宽
`duration_us = falling_capture - rising_capture` 直接当
微秒使用，`TIM2` 预分频 `83U`、周期 `0xFFFFFFFFU`，
代码把计数差按微秒解释；代码没有 `SystemClock_Config`，
1 微秒计数依赖 TIM2 时钟为 84 MHz 的假设。距离由
`(uint16_t)((avg_us * 343U) / 2000U)` 得到：声速
343 米每秒即 0.343 毫米每微秒，往返除以 2，合并为
乘 343 再除以 2000，整数除法向零截断。

`trigger_pulse` 把 PA1 拉高 `HAL_Delay(10)` 后拉低，
再清 `pulse_done` 与两个捕获值。主循环等待上限为
`waited < 50U` 次 `HAL_Delay(10)`，即最多等 500 毫秒；
超时或 `falling_capture <= rising_capture` 时打印
`no echo`，循环末尾统一 `HAL_Delay(200)`。`SAMPLE_COUNT`
为 `8U`，`average_duration` 求 8 个样本的和除以 8，
同样向零截断。`print_u32` 用 `/ 100000U` 至 `% 10U`
固定输出 6 位零填充加换行，`avg_mm` 与 `avg_us` 共用。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | 触发 TRIG | 推挽输出，高速，初始低电平 |
| PA0 | 回波 ECHO | AF1_TIM2，推挽，高速，TIM2 通道 1 输入捕获 |
| PA2 | USART2 TX | `uart_init` 配 AF7_USART2，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 换算系数 `343U` 与除数 `2000U` 成对出现：343 是
  声速，2000 是往返 2 与微秒到毫米的合并；改声速
  时只改分子，改往返口径时改除数。
- 触发高电平固定 `HAL_Delay(10)`，即 10 毫秒；等待
  上限 `50` 次 10 毫秒共 500 毫秒，`HAL_Delay(200)`
  是每轮结束的空闲间隔。
- 预分频 `83U` 假设 TIM2 时钟 84 MHz，周期
  `0xFFFFFFFFU` 让计数器走满 32 位范围，约 4295 秒
  后才回绕；时钟不同时计数单位不再是 1 微秒，
  距离整体缩放。
- `SAMPLE_COUNT` 为 8，`average_duration` 的和除以 8
  向零截断；样本数改动时 `sample_buffer` 与模运算
  上限要同步。
- `print_u32` 固定 6 位零填充，`avg_mm` 截断为
  `uint16_t` 后再扩大为 `uint32_t` 打印。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效测量打印一次
`avg_mm=` 与 `avg_us=`；无回波时打印 `no echo`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 距离整体偏大或偏小一倍 | 除数 `2000U` 被改成 `1000U` | 恢复往返除以 2 的口径 |
| 触发后立即判无回波 | 触发高电平 `HAL_Delay(10)` 被缩短 | 恢复 10 毫秒高电平 |
| 等待上限过短丢回波 | `waited < 50U` 被改小 | 恢复 50 次 10 毫秒等待 |
| 均值偏低一截 | `average_duration` 整数除法截断 | 保持和除以 8，知晓截断方向 |
| 计数单位不再是微秒 | TIM2 时钟与 84 MHz 假设不符 | 按实际 TIM2 时钟重算预分频 |

构建 VERIFIED（Round 38）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `(avg_us * 343U) / 2000U` 换算在真实回波脉宽下的硬件行为、触发 10 毫秒高电平与 50 次等待上限的硬件行为、以及预分频 `83U` 的 1 微秒计数假设。

## 深度文档（Round 65）

### 原理

本页讲 DMA 样本的实际编程方式与捕获判边。MSP
把 DMA1 Stream2 配为通道 5、字对齐、循环模式，
并链接为 `tim->hdma[TIM_DMA_ID_CC1]`；但
`store_sample` 不走 HAL 的 DMA 请求，而是直接
写寄存器：先清 `DMA_SxCR_EN`，再写
`PAR = (uint32_t)&duration_us`、
`M0AR = (uint32_t)&sample_buffer[sample_index]`、
`NDTR = 1U`，最后置位 `EN`。`PAR` 指向栈上参数
`duration_us`，函数启用后立即返回，没有等待
DMA 完成标志。循环模式与 `tim->hdma` 链接在
当前写法下不参与单字搬运，每次存储都重新编程
这四个寄存器。

`HAL_TIM_IC_CaptureCallback` 读到捕获值后，用
`HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0)` 的当前电平
判边：高电平记上升沿，低电平记下降沿并置
`pulse_done`。`trigger_pulse` 先把 PA1 拉高
`HAL_Delay(10)`，再拉低，然后才清 `pulse_done`
与两个捕获值，触发高电平期间的边沿会被清掉。
`sample_ready` 只在 `sample_index` 回绕为 0 时
置位，即每 8 个有效样本才平均一次。`main.c`
声明的 `static DMA_HandleTypeDef dma_rx` 从未
使用，MSP 中另有自己的 `dma_sample`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | 触发 TRIG | 推挽输出，高速，初始低电平 |
| PA0 | 回波 ECHO | AF1_TIM2，推挽，高速，TIM2 通道 1 输入捕获 |
| PA2 | USART2 TX | `uart_init` 配 AF7_USART2，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| DMA1 Stream2 | 样本搬运 | 通道 5，字对齐，循环模式配置 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |

### 关键参数与调优

- `store_sample` 的 `PAR` 指向栈参数，搬运必须
  在函数返回前完成；没有完成等待，样本可能
  读到被复用的栈内容。
- 判边靠 GPIO 当前电平而非中断标志；捕获与
  采样之间若电平已变，边沿归类会错。
- `ICFilter` 为 0、`ICPrescaler` 为 `DIV1`，
  周期为 `0xFFFFFFFFU`，`AutoReloadPreload`
  打开。
- `SAMPLE_COUNT` 为 8，`sample_buffer` 与模
  运算上限同步；`sample_ready` 只在回绕时置位。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready`，每 8 次有效测量打印一次
`avg_mm=` 与 `avg_us=`；无回波时打印 `no echo`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 前 7 次测量无输出 | `sample_ready` 只在第 8 个样本回绕时置位 | 知晓平均只在满 8 个样本后打印 |
| 样本偶尔读到旧值或错值 | `PAR` 指向栈参数且无 DMA 完成等待 | 等待传输完成后再返回，或改用静态源 |
| 触发后立即判无回波 | 捕获值在触发高电平后才被清零 | 保持清零顺序，知晓高电平期间边沿被丢弃 |
| 上升沿被记成下降沿 | 判边用当前 GPIO 电平而非中断标志 | 核对捕获回调的电平采样时机 |
| 只有一次测量后就平均 | `SAMPLE_COUNT` 与缓冲大小不同步 | 保持 8 与 `sample_buffer[8]` 一致 |

构建 VERIFIED（Round 38）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `store_sample` 直接编程 DMA1 Stream2 且 `PAR` 指向栈参数的硬件行为、GPIO 电平判边在真实回波下的硬件行为、以及 `sample_ready` 只在回绕时置位的硬件行为。

## 深度文档（Round 66）

### 原理

本页讲触发脉宽、等待窗口与距离换算的
整数截断。`trigger_pulse` 把 PA1 拉高
`HAL_Delay(10)` 即 10 ms 后拉低，然后清
`pulse_done` 与两个捕获值。主循环等待
`pulse_done` 最多 50 次 `HAL_Delay(10)`，
即约 500 ms 超时；超时或
`falling_capture <= rising_capture` 时打印
`no echo`。有效脉宽为下降沿减上升沿的
微秒数，TIM2 预分频 83 使计数为 1 MHz
节拍，周期 `0xFFFFFFFF` 提供 32 位计数。

`store_sample` 把脉宽存入 8 个样本的环形
缓冲；只有 `sample_index` 回绕为 0 时才
置 `sample_ready`，主循环才求平均并打印。
距离换算为 `(avg_us * 343) / 2000`，343
是 20 °C 下声速 m/s，整数除法向零截断；
结果再转 `uint16_t`，超过 65535 mm 即
约 382 ms 脉宽时回绕。`print_u32` 输出
六位零补数字加换行。每次测量后
`HAL_Delay(200)`，所以报告节奏约每
8 个有效回波打印一次。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 推挽输出，无上拉，初始拉低 |
| PA0 | HC-SR04 Echo | `GPIO_AF1_TIM2`，TIM2 CH1 双边沿输入捕获，无滤波 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| TIM2 | 捕获计时 | 预分频 83，1 MHz 节拍，32 位周期，NVIC 优先级 `(2U, 0U)` |
| DMA | 样本搬运 | DMA1 Stream2，通道 5，字对齐，`DMA_CIRCULAR`，优先级 HIGH |
| 器件 | HC-SR04 | Trig 接 PA1，Echo 接 PA0，电源与共地 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |

### 关键参数与调优

- 触发高电平固定 10 ms，远长于 HC-SR04
  要求的 10 µs 量级；缩短时仍需保证
  模块识别到触发沿。
- 等待窗口为 50 次 10 ms 轮询，约 500 ms；
  目标距离很远或回波很弱时，窗口决定
  能否等到下降沿。
- `SAMPLE_COUNT` 为 8，平均只在环形
  回绕时报告；改动样本数时报告间隔
  按比例变化。
- 声速系数 343 对应 20 °C；温度变化
  时距离换算随之偏差，换算公式中的
  2000 是 `1000 * 2` 的往返折算。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready` 后，每 8 个
有效回波打印 `avg_mm=NNNNNN` 与
`avg_us=NNNNNN`；无回波时打印 `no echo`。
首次报告约在 8 次测量后出现。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 只有 `no echo` | Echo 无信号、接线错误或等待窗口不足 | 确认 PA0 接 Echo、PA1 接 Trig 与共地，检查模块电源 |
| 长期无 `avg_mm` 输出 | 样本未凑满 8 个，`sample_ready` 未置位 | 等待足够测量次数，确认每次都有有效回波 |
| `avg_mm` 出现异常小值 | 脉宽回绕被 `falling > rising` 守卫丢弃或 `uint16_t` 回绕 | 检查目标距离与脉宽量级，远距离时核对 382 ms 上限 |
| 读数随温度漂移 | 声速系数固定为 343 | 按环境温度修正系数或接受偏差 |
| 串口无输出 | PA2 未接串口适配器 TX 或波特率不符 | 确认 115200 8N1 与共地，检查 `uart_init` 的 AF7 配置 |

构建 VERIFIED（Round 38）。
硬件行为 INCONCLUSIVE：未烧录、未验证 10 ms 触发脉宽在真实 HC-SR04 上的识别、500 ms 等待窗口下远距离回波的硬件行为、以及 `uint16_t` 距离回绕的串口打印。

## 深度文档（Round 67）

### 原理

本页讲样本搬运的寄存器
编程方式、捕获沿的判定
与计数单位的时钟换算。
`HAL_TIM_MspInit` 配置
DMA1 Stream2、通道 5、
外设到内存、字对齐、
`DMA_CIRCULAR`、优先级
HIGH，并把句柄赋给
`tim->hdma[TIM_DMA_ID_CC1]`。
但 `store_sample` 不走
HAL：直接清 `DMA_SxCR_EN`、
写 `PAR` 为栈上局部变量
`duration_us` 的地址、写
`M0AR` 为
`sample_buffer[sample_index]`、
写 `NDTR = 1` 后置 EN。
每次调用重新编程源与
目的地址，搬一个字后
`sample_index` 递增，
回绕为 0 时置
`sample_ready`。TIM 的
DMA 通道从未用 HAL
启动，搬运完全靠这段
寄存器代码。

`HAL_TIM_IC_CaptureCallback`
不看捕获标志位，而是读
PA0 的 GPIO 电平判定
上升沿或下降沿。通道
配置为双边沿、无滤波、
预分频 DIV1。`trigger_pulse`
先把 PA1 拉高 10 ms
再拉低，然后才清
`pulse_done` 与两个捕获
值；触发期间到达的回波
可能被这次清零抹掉。

计数单位由预分频 83
除以 APB1 定时器时钟
决定。复位默认状态
APB1 为 16 MHz、定时
器时钟不倍频，计数频率
为 190.476 kHz，每个
计数实际为 5.25 µs，
不是注释的 1 µs。
`avg_us` 打印的是计数
差，`avg_mm` 按计数
当微秒换算，读数约为
真实值的 1/5.25。
`falling_capture > rising_capture`
守卫丢弃计数回绕的
脉冲，32 位计数周期
为 `2^32` 个计数。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 推挽输出，无上拉，初始拉低 |
| PA0 | HC-SR04 Echo | `GPIO_AF1_TIM2`，TIM2 CH1 双边沿输入捕获，无滤波 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| TIM2 | 捕获计时 | 预分频 83，32 位周期，NVIC 优先级 `(2U, 0U)` |
| DMA | 样本搬运 | DMA1 Stream2，通道 5，字对齐，`DMA_CIRCULAR`，优先级 HIGH |
| 器件 | HC-SR04 | Trig 接 PA1，Echo 接 PA0，电源与共地 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |

### 关键参数与调优

- 预分频 `83U` 绑定 84 MHz
  注释假设；复位默认
  16 MHz 下计数单位为
  5.25 µs。改时钟后按
  实际 APB1 定时器时钟
  重算预分频。
- `store_sample` 的源地址
  是 `main` 循环里的栈
  局部变量；搬运须在
  下一次迭代覆盖前完成，
  `NDTR = 1` 的单字搬运
  在当前节奏下满足。
- `SAMPLE_COUNT` 为 8，
  只有环形回绕时才求
  平均并打印；`dma_rx`
  声明后未使用。
- 等待窗口为 50 次
  10 ms 轮询，约 500 ms；
  每次测量后 `HAL_Delay(200)`。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready` 后，
每 8 个有效回波打印
`avg_mm=NNNNNN` 与
`avg_us=NNNNNN`；无回波
时打印 `no echo`。`avg_us`
是计数差，按复位默认
时钟换算实际微秒需乘
5.25。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 距离读数约为真实值 1/5.25 | 预分频按 84 MHz 换算，APB1 为复位默认 16 MHz | 按实际 APB1 定时器时钟重算预分频 |
| 偶发丢一次测量 | 触发期间回波被清 `pulse_done` 抹掉 | 把清标志移到拉高之前，或接受偶发丢样 |
| 只有 `no echo` | Echo 无信号、接线错误或等待窗口不足 | 确认 PA0 接 Echo、PA1 接 Trig 与共地，检查模块电源 |
| 长期无 `avg_mm` 输出 | 样本未凑满 8 个，`sample_ready` 未置位 | 等待足够测量次数，确认每次都有有效回波 |

构建 VERIFIED（Round 38）。
硬件行为 INCONCLUSIVE：未烧录、未验证复位默认时钟下 5.25 µs 计数单位的硬件行为、寄存器编程搬运在真实 DMA 下的硬件行为、以及触发期间回波被清零的硬件行为。
## 深度文档（Round 68）

### 原理

本页讲距离公式的
推导、平均的截断与
搬运的同步缺口。
`avg_mm = (avg_us * 343U)
 / 2000U`：声速
343 m/s 等于 0.343
mm/µs，回波为往返，
除以 2 得 0.1715
mm/µs，即 343/2000。
`avg_us` 是 8 个样本
的整数和除以 8，
截断小数部分；`avg_mm`
再做一次整数除法
截断。`sample_ready`
在 `sample_index` 回绕
为 0（第 8 个样本
存入后）置位，主循环
清零后求平均并打印，
之后等待下一批 8
个样本。无回波时不
存样本，`sample_ready`
不置位。

`store_sample` 直接
编程 `DMA1_Stream2`
的 `PAR`、`M0AR` 与
`NDTR = 1` 后置 EN，
源地址是 `main` 循环
里的栈局部变量
`duration_us`。代码不
等 DMA 传输完成标志，
也不检查 `NDTR` 是否
归零；下一次迭代覆
盖该局部变量时搬运
应已完成，当前节奏
靠 `HAL_Delay(200)` 间隔
保证。MSP 把 DMA1
Stream2 配为 `DMA_CIRCULAR`，
但每次调用都重新
写 `M0AR` 与 `NDTR = 1`，
循环模式不参与实际
搬运。`HAL_TIM_IC_
CaptureCallback` 读
PA0 电平判上升沿或
下降沿，不看捕获
标志位；重复上升沿
会覆盖 `rising_capture`。

单次测量下限：触发
拉高 10 ms，等待
循环至少一次 10 ms
轮询，之后 `HAL_Delay(200)`，
每轮至少约 220 ms；
8 个样本凑齐至少
约 1.76 秒才首次
打印平均值。`print_u32`
固定输出 6 位零补
数字加换行。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 推挽输出，无上拉，初始拉低 |
| PA0 | HC-SR04 Echo | `GPIO_AF1_TIM2`，TIM2 CH1 双边沿输入捕获，无滤波 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| TIM2 | 捕获计时 | 预分频 83，32 位周期，NVIC 优先级 `(2U, 0U)` |
| DMA | 样本搬运 | DMA1 Stream2，通道 5，字对齐，`DMA_CIRCULAR`，优先级 HIGH |
| 器件 | HC-SR04 | Trig 接 PA1，Echo 接 PA0，电源与共地 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |

### 关键参数与调优

- `avg_mm` 公式为
  计数当微秒时成立；
  计数单位拉伸时
  读数同比例偏差，
  先校准计数单位
  再用公式。
- 平均与换算都用
  整数除法截断，
  两次截断合计
  误差小于约 1.2 mm
  （计数单位
  校准后）。
- `store_sample` 无
  完成等待；缩短
  循环间隔前先加
  DMA 完成检查。
- 首次平均至少约
  1.76 秒；勿在
  首批 8 个样本前
  判定无输出。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready` 后，
每 8 个有效回波打印
`avg_mm=NNNNNN` 与
`avg_us=NNNNNN`；无回波
时打印 `no echo`。`avg_us`
是计数差，按复位默认
时钟换算实际微秒需乘
5.25。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 首次 `avg_mm` 延迟约 2 秒以上 | 需凑满 8 个样本，每轮至少约 220 ms | 等待首批 8 个样本后再判断 |
| 样本偶发错位 | `store_sample` 无完成等待，栈变量被覆盖 | 加 DMA 完成标志检查再继续 |
| `avg_mm` 恒为 0 | 计数差很小或截断，`avg_us` 打印可对照 | 先看 `avg_us`，再按计数单位换算 |
| 只有 `no echo` | Echo 无信号或等待窗口不足 | 确认 PA0 接 Echo、PA1 接 Trig 与共地 |

构建 VERIFIED（Round 38）。
硬件行为 INCONCLUSIVE：未烧录、未验证距离公式截断在真实回波下的硬件行为、搬运无完成等待的硬件行为、以及首次平均延迟的硬件行为。

## 深度文档（Round 69）

### 原理

本页讲一次测量的物理过程与读数的推导。PA1 拉高 10 ms 发出触发脉冲，传感器随后发出超声波，PA0 的回波引脚在收到反射波时拉高，脉冲宽度就是声波往返的时间。TIM2 CH1 以双边沿输入捕获记录上升沿与下降沿的计数值，`falling_capture - rising_capture` 是脉宽。预分频 83 在 84 MHz 的算术下得到 1 µs 一个计数，距离按声速 343 m/s 换算：0.343 mm/µs 除以往返的 2，得 `avg_mm = avg_us * 343 / 2000`。每凑满 8 个有效样本，固件对 8 个脉宽取整数平均，再打印 `avg_mm=` 与 `avg_us=`。

等待窗口为 50 次 `HAL_Delay(10)`，即 500 ms；窗口内没有下降沿就打印 `no echo`，这一轮不存样本。触发周期由 10 ms 触发、最多 500 ms 等待与 200 ms 间隔决定，单轮下限约 220 ms，首次平均至少要等 8 个成功样本。`store_sample` 直接编程 DMA1 Stream2 的 `PAR`、`M0AR` 与 `NDTR` 把一个脉宽搬进环形缓冲，不等搬运完成标志。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 推挽输出，不上拉，初始拉低 |
| PA0 | HC-SR04 Echo | `GPIO_AF1_TIM2`，双边沿输入捕获，通道 1 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| 定时 | TIM2 捕获 | 预分频 83，周期 `0xFFFFFFFF`，NVIC 优先级 `(2U, 0U)` |
| DMA | 样本搬运 | DMA1 Stream2，通道 5，字对齐，`DMA_CIRCULAR`，优先级 HIGH |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

PA0 的上升沿与下降沿由捕获回调读 PA0 当前电平区分，不看捕获标志位。八个实例中没有 `SystemClock_Config`；计数单位按 84 MHz 的算术写定，复位默认时钟下实际计数单位会变，距离公式的换算随之偏离。

### 关键参数与调优

- `SAMPLE_COUNT` 为 8，平均只在环形缓冲回绕后计算；改样本数时同步改 `sample_buffer` 尺寸与回绕判断。
- 等待窗口 500 ms 对应的脉宽上限按公式换算约 85750 mm，但 `avg_mm` 是 `uint16_t`，超过 65535 mm 时回绕；实际量程受此上限约束。
- 触发脉宽为 `HAL_Delay(10)` 的 10 ms，间隔为 `HAL_Delay(200)` 的 200 ms；缩短间隔会加快采样，也会缩短搬运的完成裕量。
- 预分频 83 与主频绑定：改主频时同步改预分频，否则 1 µs 计数假设不成立。

### 预期输出与故障排查

预期输出：先打印一次 `hcsr04-dma ready`，之后每凑满 8 个有效回波打印 `avg_mm=NNNNNN` 与 `avg_us=NNNNNN`；无回波的轮次打印 `no echo`。`avg_mm` 与 `avg_us` 均为 6 位零补数字。首次平均出现在第 8 个成功样本之后，不早于约 1.76 秒。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 只有 `no echo` | 回波未到达，或 PA0 未接 Echo | 核对 PA1/PA0 接线与传感器供电，确认有反射面 |
| `avg_mm` 随距离增大而跳变 | `uint16_t` 在 65535 mm 处回绕 | 把量程限制在 65535 mm 以内再解读 |
| 距离读数整体偏大或偏小 | 计数单位随主频变化，1 µs 假设不成立 | 核对主频与预分频 83 的组合 |
| 长时间不打印平均值 | 成功样本不足 8 个，无回波轮次不存样本 | 检查回波质量，`no echo` 的轮次不计入 |
| 偶发平均值异常 | 搬运无完成等待，样本在间隔内被覆盖 | 保持 200 ms 间隔，或补搬运完成等待 |

构建 VERIFIED（Round 38）。
硬件行为 INCONCLUSIVE：未烧录、未验证回波捕获与距离换算在真实 HC-SR04 下的硬件行为、等待窗口内无回波的硬件行为、以及 DMA 搬运时序的硬件行为。

## 深度文档（Round 70）

### 原理

本页讲触发窗口内的竞态、边沿判别方式与样本搬运的编程方式。`trigger_pulse` 先把 PA1 拉高 10 ms，再拉低，最后才清 `pulse_done`、`rising_capture` 与 `falling_capture`；触发高电平期间若回波已经到达，捕获回调会先置 `pulse_done`，随即被 `trigger_pulse` 的清零覆盖，这一轮的回波丢失。`HAL_TIM_IC_CaptureCallback` 不看捕获标志位，而是读 PA0 当前电平区分上升沿与下降沿：电平高记上升沿，电平低记下降沿并置 `pulse_done`。

TIM2 预分频 83 按 84 MHz 算术得到 1 µs 一个计数，周期为 `0xFFFFFFFF`，计数器约 4294.97 秒回绕一次；等待窗口只有 500 ms，`falling_capture > rising_capture` 的检查在窗口内不会因回绕误判，跨回绕的脉宽会被判为无回波。`store_sample` 直接编程 DMA1 Stream2 的寄存器：先清 `EN`，把 `PAR` 指向栈上的 `duration_us`，`M0AR` 指向 `sample_buffer[sample_index]`，`NDTR` 设为 1，再置 `EN`，不等搬运完成标志。MSP 里用 HAL 配置的 `dma_sample` 已绑定到 `tim->hdma[TIM_DMA_ID_CC1]`，但 `store_sample` 不走 HAL DMA 启动接口。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 推挽输出，不上拉，初始拉低 |
| PA0 | HC-SR04 Echo | `GPIO_AF1_TIM2`，双边沿输入捕获，通道 1 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| 定时 | TIM2 捕获 | 预分频 83，周期 `0xFFFFFFFF`，NVIC 优先级 `(2U, 0U)` |
| DMA | 样本搬运 | DMA1 Stream2，通道 5，字对齐，`DMA_CIRCULAR`，优先级 HIGH |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

输入捕获配置为双边沿、`ICPrescaler` 除 1、`ICFilter` 为 0。八个实例中没有 `SystemClock_Config`；计数单位按 84 MHz 的算术写定，复位默认时钟下实际计数单位会变，距离公式的换算随之偏离。

### 关键参数与调优

- `SAMPLE_COUNT` 为 8，平均只在环形缓冲回绕后计算；改样本数时同步改 `sample_buffer` 尺寸与回绕判断。
- 等待窗口 500 ms 对应的脉宽上限按公式换算约 85750 mm，但 `avg_mm` 是 `uint16_t`，超过 65535 mm 时回绕；实际量程受此上限约束。
- 触发脉宽为 `HAL_Delay(10)` 的 10 ms，间隔为 `HAL_Delay(200)` 的 200 ms；缩短间隔会加快采样，也会缩短搬运的完成裕量。
- `average_duration` 用整数除法求平均，向下截断；`print_u32` 固定输出 6 位零补数字加换行。

### 预期输出与故障排查

预期输出：先打印一次 `hcsr04-dma ready`，之后每凑满 8 个有效回波打印 `avg_mm=NNNNNN` 与 `avg_us=NNNNNN`；无回波的轮次打印 `no echo`。`avg_mm` 与 `avg_us` 均为 6 位零补数字。首次平均出现在第 8 个成功样本之后，不早于约 1.76 秒。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 只有 `no echo` | 回波未到达，或 PA0 未接 Echo | 核对 PA1/PA0 接线与传感器供电，确认有反射面 |
| `avg_mm` 随距离增大而跳变 | `uint16_t` 在 65535 mm 处回绕 | 把量程限制在 65535 mm 以内再解读 |
| 距离读数整体偏大或偏小 | 计数单位随主频变化，1 µs 假设不成立 | 核对主频与预分频 83 的组合 |
| 长时间不打印平均值 | 成功样本不足 8 个，无回波轮次不存样本 | 检查回波质量，`no echo` 的轮次不计入 |
| 偶发平均值异常 | 搬运无完成等待，样本在间隔内被覆盖 | 保持 200 ms 间隔，或补搬运完成等待 |

构建 VERIFIED（Round 38）。
硬件行为 INCONCLUSIVE：未烧录、未验证触发窗口内竞态的硬件行为、边沿判别与 DMA 寄存器编程搬运在真实 HC-SR04 下的硬件行为、以及计数单位随主频变化的硬件行为。

## 深度文档（Round 71）

### 原理

本页讲零哨兵碰撞、引脚电平判边与首报时延预算。`trigger_pulse` 拉高 PA1 十毫秒后拉低，并把 `pulse_done`、`rising_capture`、`falling_capture` 都清零。`HAL_TIM_IC_CaptureCallback` 不看捕获的边沿标志，而是用 `HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0)` 的当前电平判别上升沿与下降沿。若上升沿漏采而先采到下降沿，`rising_capture` 仍为清零值 0，`falling_capture > rising_capture` 的校验照样通过，`falling_capture - 0` 被当作脉宽存入环形缓冲，得到一个虚假样本。`sample_ready` 只在 `sample_index` 绕回 0 时置位，即第 8 个有效样本存入后才打印平均值。单轮耗时：有回波时触发 10 ms 加轮询等待（`HAL_Delay(10)` 粒度，最多 10 ms）加间隔 200 ms，约 220 ms，首报约需 8 轮即 1.8 秒；无回波时等待 50 次 `HAL_Delay(10)` 共 500 ms 再加 200 ms，约 710 ms，且该轮不存样本，首报被推迟。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | 触发 Trig | 推挽输出，不上拉，高速；初始低电平 |
| PA0 | 回波 Echo | `GPIO_AF1_TIM2`，推挽，高速，不上拉；TIM2 CH1 双边沿输入捕获 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| TIM2 | 计数器 | 预分频 83，32 位周期 0xFFFFFFFF，自动重载预装载使能 |
| DMA | 样本搬运 | DMA1 Stream2，通道 5，字对齐，`DMA_CIRCULAR`，优先级 HIGH |

`HAL_TIM_MspInit` 使能 TIM2 时钟并初始化 DMA1 Stream2，把它挂到 `tim->hdma[TIM_DMA_ID_CC1]`。`store_sample` 直接编程 `DMA1_Stream2` 寄存器搬运单个字。`avg_mm = avg_us * 343 / 2000`，343 m/s 为声速，2000 包含往返除 2 与单位换算。

### 关键参数与调优

- 零哨兵碰撞来自 `rising_capture` 清零值与合法计数 0 的重叠；用有效标志位区分“未捕获”与“捕获到 0”可堵住虚假样本。
- 边沿判别用引脚电平而非捕获标志，依赖中断在边沿后及时执行；回波脉宽过短时电平可能已翻转。
- 首报时延由 8 个有效样本决定，无回波轮次不计入；要缩短首报需减小 `SAMPLE_COUNT` 或缩短 200 ms 间隔。
- 等待上限 50 次 `HAL_Delay(10)` 即 500 ms，对应约 85.75 m 量程上限，超出此距离的回波按无回波处理。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready` 后，每积累 8 个有效样本打印一组 `avg_mm=` 与 `avg_us=`（各 6 位十进制加换行），无回波轮次打印 `no echo`。首次平均值约在 1.8 秒后出现。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 平均值偶发异常大 | 上升沿漏采，下降沿与清零值 0 相减成虚假样本 | 用有效标志位区分未捕获与计数 0 |
| 长时间不打印平均值 | 有效样本不足 8 个，无回波轮次不存样本 | 检查回波质量，首报需 8 个有效轮次 |
| 边沿判别偶发颠倒 | 用引脚电平判边，中断延迟后电平已翻转 | 改用捕获边沿标志判别 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 71，`arm-none-eabi-size`：text 59400，data 9，bss 1420，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证零哨兵碰撞与首报时延在真实 HC-SR04 下的硬件行为。

## 深度文档（Round 72）

### 原理

本页讲计数到距离的换算链与时钟假设。TIM2 预分频 83、周期 0xFFFFFFFF 是按 84 MHz 定时器时钟设计的 1 µs 计数；复位默认时钟为 HSI 16 MHz、APB 预分频 1，定时器时钟 16 MHz 除以 84 得约 190476 Hz，计数单位实际为 5.25 µs。`falling_capture - rising_capture` 得到的是计数差，代码把它直接命名为 `duration_us` 并按微秒使用，所以复位默认时钟下 `avg_us` 与 `avg_mm` 都被放大约 5.25 倍。换算本身为 `avg_mm = (avg_us * 343) / 2000`：343 是声速 m/s，2000 包含往返除 2 与单位换算。`average_duration` 先把 8 个样本相加再整除 8，`avg_mm` 再整除 2000，两次整数除法都向零截断，样本非负时即向下取整，平均值截断损失不到 1 µs（对应 0.1715 mm），距离截断损失不到 1 mm，报告值恒不大于真实换算值，总偏差小于约 1.18 mm。`sample_index` 只在存入有效样本时前进，无回波轮次不存样本、不推进索引，`sample_ready` 只在索引绕回 0 后置位，即第 8 个有效样本存入后才打印平均值。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | 触发 Trig | 推挽输出，不上拉，高速；初始低电平 |
| PA0 | 回波 Echo | `GPIO_AF1_TIM2`，推挽，高速，不上拉；TIM2 CH1 双边沿输入捕获 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| TIM2 | 计数器 | 预分频 83，32 位周期 0xFFFFFFFF，自动重载预装载使能 |
| DMA | 样本搬运 | DMA1 Stream2，通道 5，字对齐，`DMA_CIRCULAR`，优先级 HIGH |

`HAL_TIM_MspInit` 使能 TIM2 时钟并初始化 DMA1 Stream2，把它挂到 `tim->hdma[TIM_DMA_ID_CC1]`。`store_sample` 每次存样本都直接编程 `DMA1_Stream2` 的 `PAR`、`M0AR` 与 `NDTR = 1`，再使能流。触发脉冲为 PA1 拉高 `HAL_Delay(10)` 后拉低，等待上限 50 次 `HAL_Delay(10)` 共 500 ms，每轮后 `HAL_Delay(200)`。

### 关键参数与调优

- 预分频 83 编码了 84 MHz 定时器时钟的假设：复位默认时钟下计数单位为 5.25 µs，距离被放大约 5.25 倍。要恢复 1 µs 计数，把预分频改为 15（16 MHz / 16 = 1 MHz），32 位周期对应约 4295 秒回绕，或配置系统时钟到 84 MHz。
- `avg_us` 的名字假设计数单位为微秒：改时钟或预分频后先复核计数单位，再决定是否改换算公式。
- 两次整数除法都向下偏：报告的 `avg_mm` 恒不大于真实换算值，偏差上限约 1.18 mm。
- 环形缓冲只收有效样本：无回波轮次不占槽位，`SAMPLE_COUNT` 决定的是有效样本数，不是轮次数。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready` 后，每积累 8 个有效样本打印一组 `avg_mm=` 与 `avg_us=`（各 6 位十进制加换行），无回波轮次打印 `no echo`。复位默认时钟下 `avg_us` 是计数而非微秒，`avg_mm` 数值偏大约 5.25 倍。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 距离读数偏大约 5 倍 | TIM2 预分频按 84 MHz 设计，复位时钟下计数单位为 5.25 µs | 把预分频改为 15，或配置系统时钟到 84 MHz |
| `avg_mm` 恒比手测略小 | 两次整数除法向下截断，总偏差小于约 1.18 mm | 按截断下界解释读数，必要时改用四舍五入 |
| 无回波后平均值迟迟不更新 | 无回波轮次不存样本，索引不推进 | 检查回波质量，等待 8 个有效样本 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 72，`arm-none-eabi-size`：text 59400，data 9，bss 1420，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证计数到距离换算链与时钟假设在真实 HC-SR04 下的硬件行为。

## 深度文档（Round 73）

### 原理

本页讲 `uint16_t` 截断带来的距离回绕。`average_duration` 先把 8 个有效样本相加再整除 8，得到 `uint32_t avg_us`，随后 `avg_mm = (uint16_t)((avg_us * 343U) / 2000U)`。换算结果先按 `uint32_t` 算出，再截成 `uint16_t`，超过 65535 的距离会按模 65536 回绕。`avg_us` 大于 382128 个计数时换算值就超过 65535：标称 1 µs 计数下对应约 382 ms 的脉宽，距离约 65.5 m。等待上限是 50 次 `HAL_Delay(10)` 共 500 ms，脉宽上限的换算值是 85750 mm，打印时会回绕成 20214。`print_u32` 恒发 6 位十进制，宽度足以容纳 85750，截断只发生在 `uint16_t` 的强制转换那一步，打印函数本身没有限制。复位默认时钟下计数单位为 5.25 µs，`avg_us` 的数值被放大约 5.25 倍，回绕阈值对应的实际脉宽约 72.8 ms，距离回绕更容易触发。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | 触发 Trig | 推挽输出，不上拉，高速；初始低电平 |
| PA0 | 回波 Echo | `GPIO_AF1_TIM2`，推挽，高速，不上拉；TIM2 CH1 双边沿输入捕获 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| TIM2 | 计数器 | 预分频 83，32 位周期 0xFFFFFFFF，自动重载预装载使能 |
| DMA | 样本搬运 | DMA1 Stream2，通道 5，字对齐，`DMA_CIRCULAR`，优先级 HIGH |

`HAL_TIM_MspInit` 使能 TIM2 时钟并初始化 DMA1 Stream2，把它挂到 `tim->hdma[TIM_DMA_ID_CC1]`。`store_sample` 每次存样本都直接编程 `DMA1_Stream2` 的 `PAR`、`M0AR` 与 `NDTR = 1`，再使能流。触发脉冲为 PA1 拉高 `HAL_Delay(10)` 后拉低，等待上限 50 次 `HAL_Delay(10)` 共 500 ms，每轮后 `HAL_Delay(200)`。

### 关键参数与调优

- `avg_mm` 用 `uint16_t` 承载：脉宽超过约 382 ms（标称计数）时距离按模 65536 回绕，改成 `uint32_t` 即可消除。
- 等待上限 500 ms 决定了脉宽上限：缩短等待窗口能避开回绕，但会丢掉远距离回波。
- 计数单位取决于预分频：复位默认时钟下单位为 5.25 µs，回绕阈值对应的实际脉宽约 72.8 ms。
- `avg_us` 保持 `uint32_t`：平均值本身不会截断，截断只发生在换算后的 `uint16_t` 转换。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready` 后，每积累 8 个有效样本打印一组 `avg_mm=` 与 `avg_us=`（各 6 位十进制加换行），无回波轮次打印 `no echo`。`avg_mm` 恒在 0 至 65535 之间，`avg_us` 可以超过 382128，此时 `avg_mm` 已回绕。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 距离突然从约 65 m 掉到 0 附近 | `avg_mm` 截成 `uint16_t` 后按模 65536 回绕 | 把 `avg_mm` 改成 `uint32_t`，或缩短等待窗口 |
| `avg_mm` 从不大于 65535 | `uint16_t` 转换封顶，`print_u32` 的 6 位宽度未被用满 | 按回绕解释读数，或去掉 `uint16_t` 截断 |
| 回绕阈值比标称值来得早 | 复位默认时钟下计数单位为 5.25 µs | 按实际计数单位复核阈值，或把预分频改为 15 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 73，`arm-none-eabi-size`：text 59400，data 9，bss 1420，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `uint16_t` 截断回绕在真实 HC-SR04 下的硬件行为。

## 深度文档（Round 74）

### 原理

本页讲边沿判别靠 GPIO 电平与直接编程 DMA 寄存器。`HAL_TIM_IC_CaptureCallback` 不看捕获的边沿标志，而是读 PA0 当前电平：高电平记 `rising_capture`，低电平记 `falling_capture` 并置 `pulse_done`。`trigger_pulse` 先拉高 PA1、`HAL_Delay(10)`、拉低，然后才清 `pulse_done`、`rising_capture`、`falling_capture`，触发高电平期间发生的捕获会被这次清零丢弃。`store_sample` 不走 HAL DMA 接口，直接操作 `DMA1_Stream2`：清 `EN`、写 `PAR = &duration_us`（`main` 循环里的局部变量地址）、写 `M0AR = &sample_buffer[sample_index]`、`NDTR = 1`、再置 `EN`，随后立即 `sample_index = (sample_index + 1U) % SAMPLE_COUNT`，不等待搬运完成。MSP 里把该流配成 `DMA_CIRCULAR`，但每次存样本都重写 `NDTR = 1`，环形推进靠 `sample_index` 取模完成，循环模式本身不驱动环。主循环只在 `pulse_done && falling_capture > rising_capture` 时存样本，`falling_capture <= rising_capture`（首个边沿就是下降沿或计数回绕）时落入 `no echo` 分支。输入捕获配置为 `TIM_ICPOLARITY_BOTHEDGE`、`TIM_ICPSC_DIV1`、`ICFilter = 0`，TIM2 预分频 83、周期 `0xFFFFFFFF`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | 触发 Trig | 推挽输出，不上拉，高速；初始低电平 |
| PA0 | 回波 Echo | `GPIO_AF1_TIM2`，推挽，高速，不上拉；TIM2 CH1 双边沿输入捕获 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | `GPIO_AF7_USART2`，推挽，高速，不上拉；本例只发送 |
| TIM2 | 计数器 | 预分频 83，32 位周期 0xFFFFFFFF，自动重载预装载使能 |
| DMA | 样本搬运 | DMA1 Stream2，通道 5，字对齐，`DMA_CIRCULAR`，优先级 HIGH |

`HAL_TIM_MspInit` 使能 TIM2 时钟并初始化 DMA1 Stream2，把它挂到 `tim->hdma[TIM_DMA_ID_CC1]`。`HAL_MspInit` 使能 GPIOA 与 DMA1 时钟。触发脉冲为 PA1 拉高 `HAL_Delay(10)` 后拉低，等待上限 50 次 `HAL_Delay(10)` 共 500 ms，每轮后 `HAL_Delay(200)`。

### 关键参数与调优

- 边沿判别读 GPIO 电平：PA0 的上拉/下拉状态或捕获时刻的电平抖动会直接改变上升/下降沿的归类。
- `store_sample` 立即推进索引：DMA 搬运未确认完成就进入下一轮，`duration_us` 局部变量的地址在下一轮被复用。
- `ICFilter = 0` 不滤波：Echo 信号毛刺会产生多余捕获，`pulse_done` 会在首个下降沿即置位。
- `falling_capture > rising_capture` 守卫：计数回绕的长脉宽会被判为无回波，改用有符号差值需同步处理回绕。

### 预期输出与故障排查

预期输出：`hcsr04-dma ready` 后，每积累 8 个有效样本打印一组 `avg_mm=` 与 `avg_us=`（各 6 位十进制加换行），无回波轮次打印 `no echo`。复位默认时钟下 `avg_us` 是计数而非微秒，`avg_mm` 数值偏大约 5.25 倍。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 偶发把下降沿记成上升沿 | 边沿判别读的是 PA0 当前电平而非捕获标志 | 在回调里按捕获边沿标志判别，或确认 PA0 电平采样时刻 |
| 触发后首个回波被丢弃 | `trigger_pulse` 在拉低 Trig 之后才清零捕获变量 | 把清零移到拉高 Trig 之前 |
| 样本偶发写错槽位 | `store_sample` 不等 DMA 完成即推进 `sample_index` | 等待传输完成标志后再推进索引 |
| 长距离读数变成 `no echo` | `falling_capture > rising_capture` 守卫拒绝回绕后的计数 | 按计数回绕处理差值，或缩短等待窗口 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 74，`arm-none-eabi-size`：text 59400，data 9，bss 1420，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 GPIO 电平边沿判别与直接编程 DMA 寄存器在真实 HC-SR04 下的硬件行为。

## 深度文档（Round 75）

### 原理

本页讲距离换算与采样节律。`TIM2` 预分频 83 把 84 MHz 计数时钟降为 1 MHz，捕获值即微秒数，Period 设为 `0xFFFFFFFF` 使计数器近乎自由运行。`trigger_pulse` 拉高 PA1 持续 10 ms 后拉低，随后等待 `pulse_done` 最多 50 次 `HAL_Delay(10)`，即 500 ms 超时；只有 `falling_capture > rising_capture` 时才把 `falling_capture - rising_capture` 存入环形缓冲。`average_duration` 对 `SAMPLE_COUNT` 8 个样本求和后整数除以 8，`avg_mm` 用 `(avg_us * 343U) / 2000U` 换算：343 是声速 m/s，乘以微秒再除以 2000 等于声程除以 2 换算成毫米。`sample_ready` 只在 `sample_index` 回绕到 0 时置位，所以第一次报告要等满 8 次有效采样；超时打印 `no echo` 的轮次不计入样本。每轮结束 `HAL_Delay(200)`，两次触发间隔至少 200 ms 加等待时间。计数器在 1 MHz 下约 4295 秒回绕一次，`falling_capture > rising_capture` 的判据在回绕跨越时可能误判。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 推挽输出，不上拉，高速，初始低电平 |
| PA0 | HC-SR04 Echo | `GPIO_AF1_TIM2`，推挽，高速，不上拉 |
| PA2 / PA3 | USART2 TX / RX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| 器件 | HC-SR04 | 超声波测距，触发脉冲 10 ms |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld` |

`HAL_MspInit` 使能 GPIOA 与 DMA1 时钟，`HAL_TIM_MspInit` 使能 TIM2 时钟并把 `dma_sample`（DMA1 Stream2，通道 5，字对齐，循环模式，优先级高）挂到 `tim->hdma[TIM_DMA_ID_CC1]`。`echo_init` 配置 `TIM_CHANNEL_1` 双边沿捕获，`ICFilter` 为 0。串口 115200 8N1，无流控。

### 关键参数与调优

- 超时预算 50 × 10 ms = 500 ms：对应约 85 m 量程上限，缩短超时会把远距离回波判为无回波。
- 换算系数 343/2000：声速随温度变化，室内温度约 20 ℃ 时 343 m/s 合理，户外测量时按温度修正系数。
- 平均窗口 8 个样本：窗口越大读数越稳，首次报告越晚，改 `SAMPLE_COUNT` 时 `sample_ready` 的回绕判据自动跟随。
- 计数器 Period `0xFFFFFFFF`：约 4295 秒回绕一次，长跑测试需处理回绕，短测可忽略。

### 预期输出与故障排查

预期输出：先打印 `hcsr04-dma ready`，前 7 次有效采样无输出，满 8 次后打印 `avg_mm=NNNNNN` 与 `avg_us=NNNNNN`，之后每 8 次有效采样报告一次；无回波的轮次打印 `no echo`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 长时间只打印 `no echo` | 回波未到达或超时 500 ms 不够 | 检查 Echo 接线与量程，必要时延长等待次数 |
| 首次报告迟迟不出现 | 有效样本未满 8 个 | 统计有效采样次数，超时轮次不计入 |
| 距离读数系统性偏大 | 声速系数与环境温度不符 | 按温度修正 343 系数后复测 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 75，`arm-none-eabi-size`：text 59400，data 9，bss 1420，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证距离换算与采样节律在真实 HC-SR04 下的硬件行为。

## 深度文档（Round 76）

### 原理

本页讲捕获判边、DMA 存样与报告触发。`HAL_TIM_IC_CaptureCallback` 不看中断标志位，而是读 PA0 的当前电平：高电平记为 `rising_capture`，低电平记为 `falling_capture` 并置 `pulse_done`，判边依赖中断及时响应。`store_sample` 不走 HAL，而是直接编程 DMA1 Stream2 的寄存器：清 `CR` 的使能位，写 `PAR` 为 `duration_us` 的地址、`M0AR` 为 `sample_buffer[sample_index]` 的地址、`NDTR` 为 1，再置使能位，随后立即推进 `sample_index`，不等待传输完成。`duration_us` 是 `main` 循环里的局部变量，函数返回后栈帧可能被复用，单字传输通常来得及，但代码里没有任何完成等待。MSP 里配置的 `dma_sample`（DMA1 Stream2，通道 5，字对齐，循环模式）只挂到 `tim->hdma[TIM_DMA_ID_CC1]`，`HAL_TIM_IC_Start_IT` 只启动中断捕获，定时器的 DMA 请求未在代码里使能，所以存样实际走的是 `store_sample` 的手工编程。`trigger_pulse` 先拉高 PA1 等 10 ms 再拉低，随后才清 `pulse_done`、`rising_capture`、`falling_capture`。`sample_ready` 只在 `sample_index` 回绕到 0 时置位，报告只在 `pulse_done` 且 `falling_capture > rising_capture` 的分支里检查并清零它。`avg_mm` 用 `uint16_t` 截断 `(avg_us * 343U) / 2000U`，`avg_us` 最大约 500000 时乘积约 1.7 亿，不溢出 `uint32_t`；`print_u32` 固定输出 6 位，超过 999999 的值按位取模显示。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA1 | HC-SR04 Trig | 推挽输出，不上拉，高速，初始低电平 |
| PA0 | HC-SR04 Echo | `GPIO_AF1_TIM2`，推挽，高速，不上拉 |
| PA2 / PA3 | USART2 TX / RX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| 器件 | HC-SR04 | 超声波测距，触发脉冲 10 ms |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld`（FLASH 1 MiB / RAM 128 KiB，栈 0x400） |
| 串口 | 调试输出 | 115200 8N1，无流控 |

`HAL_MspInit` 使能 GPIOA 与 DMA1 时钟，`HAL_TIM_MspInit` 使能 TIM2 时钟并配置 `dma_sample`。`echo_init` 配置 `TIM_CHANNEL_1` 双边沿捕获，`ICPrescaler` 为 DIV1、`ICFilter` 为 0，预分频 83 把 84 MHz 计数时钟降为 1 MHz，捕获值即微秒数。`CMakeLists.txt` 链接 `stm32f4xx_hal_tim.c` 与 `stm32f4xx_hal_tim_ex.c`。

### 关键参数与调优

- 存样不等待 DMA 完成：下一次 `store_sample` 若在上一次单字传输完成前重写 `PAR`/`M0AR`，样本可能写错槽位，需要时先等传输完成标志再推进索引。
- 判边读电平而非边沿标志：中断延迟超过半个脉冲宽度时上升沿可能被记成下降沿，`pulse_done` 提前置位后本轮按 `falling_capture > rising_capture` 守卫拒绝。
- 循环模式对 `NDTR = 1` 的单字存样没有作用：每次存样都重新编程寄存器，`DMA_CIRCULAR` 只保留在 MSP 配置里。
- 超时预算 50 × 10 ms = 500 ms：缩短超时会把远距离回波判为无回波，延长超时会拉长每轮节拍。
- 平均窗口 8 个样本：窗口越大读数越稳，首次报告越晚，`sample_ready` 的回绕判据随 `SAMPLE_COUNT` 自动跟随。

### 预期输出与故障排查

预期输出：先打印 `hcsr04-dma ready`，前 7 次有效采样无输出，满 8 次后打印 `avg_mm=NNNNNN` 与 `avg_us=NNNNNN`，之后每 8 次有效采样报告一次；无回波的轮次打印 `no echo`。每轮结束 `HAL_Delay(200)`，两次触发间隔至少 200 ms 加等待时间。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 样本偶发写错槽位 | `store_sample` 不等 DMA 完成即推进 `sample_index` | 等待传输完成标志后再推进索引 |
| 上升沿被记成下降沿 | 捕获回调按当前电平判边，中断延迟过大 | 缩短中断响应路径，或改用边沿标志判别 |
| 长距离读数变成 `no echo` | `falling_capture > rising_capture` 守卫拒绝回绕后的计数 | 按计数回绕处理差值，或缩短等待窗口 |
| 首次报告迟迟不出现 | 有效样本未满 8 个 | 统计有效采样次数，超时轮次不计入 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 76，`arm-none-eabi-size`：text 59400，data 9，bss 1420，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证手工编程 DMA 存样与电平判边在真实 HC-SR04 下的硬件行为。
