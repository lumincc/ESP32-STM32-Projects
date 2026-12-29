# adc-filtered — STM32F407 ADC single-channel sampling with filtering

## 目的

Sample ADC1 channel 4 once per loop, average eight conversions,
and smooth the result with an exponential filter, printing raw
and filtered millivolts over UART.

## 原理

PA4 is an analog input on ADC1 channel 4. `HAL_ADC_Init()` sets
12-bit resolution, software trigger, single conversion, and 15-cycle
sampling. Eight conversions are averaged, converted to millivolts
with a 3.3 V reference, then smoothed by an exponential filter
(`filtered += (mv - filtered) / 4`). Results print over
USART2 (PA2/PA3, 115200 8N1). Independent rewrite; reference
the local STM32 tutorial archive Hardware/ADC direction (F103
bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| ADC1 channel 4 | PA4 | No external device needed |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

No external hardware is needed; the on-board ADC is used.

## 预期行为

After flashing, UART prints `adc-filtered ready`, then every
500 ms prints `adc=NNNNN`, `mv=NNNNN`, and `filtered_mv=NNNNN`.
The filtered value converges smoothly toward the raw value.

## 构建

```sh
cmake -S examples/stm32f4/adc-filtered -B build/adc-filtered \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/adc-filtered
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
checking that filtered_mv tracks mv smoothly on USART2.

## 状态

Build VERIFIED (Round 28). Hardware INCONCLUSIVE — on-board ADC
behavior was not flashed or observed.

## 深度文档（Round 45）

### 原理

`adc-filtered` 在 ADC1 通道 4（PA4）上做软件滤波演示：每轮取 8 次
单次软件触发转换，取平均值，再换算为毫伏，最后用一阶指数滤波
`filtered = filtered + (mv - filtered) / 4` 平滑输出。ADC 配置为
12 位、右对齐、单通道、采样时间 15 周期、时钟分频 PCLK/2；每轮
转换用 `HAL_ADC_Start` + `HAL_ADC_PollForConversion(..., 10U)` 轮询，
失败的采样不计入平均（`count` 只统计成功次数，`count == 0` 时
`value` 取 0）。滤波状态 `filtered_mv` 是静态变量，首次采样直接
初始化为 `mv`，之后每轮向 `mv` 靠近四分之一步长。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| ADC1 IN4 | PA4 | `GPIO_MODE_ANALOG`，`GPIO_NOPULL` |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | 电位器 / 分压电阻 / 传感器 | 输入电压 0–3.3 V |

ADC 参数：`ADC_CLOCKPRESCALER_PCLK_DIV2`、`ADC_RESOLUTION_12B`、
`ADC_DATAALIGN_RIGHT`、`ScanConvMode = DISABLE`、
`ContinuousConvMode = DISABLE`、`ADC_SOFTWARE_START`。

### 关键参数与调优

- 采样数 8 与采样时间 15 周期：8 次平均压制随机噪声，15 周期
  采样时间适合阻抗不高的源；高阻抗源（如分压电阻很大）应把
  `ADC_SAMPLETIME_15CYCLES` 改为 84/144 周期并在输入端加电容。
- 指数滤波系数 1/4：`delta / 4` 的整数除法对负 `delta` 向零截断，
  下行速度略慢于上行；需要对称响应时用 `(delta + 2) / 4` 之类
  的舍入修正，或改用 `alpha` 浮点实现。
- 毫伏换算 `mv = (value * 3300U) / 4095U`：假设满量程 3.3 V、
  12 位 4095。换用外部参考或不同 VDDA 时必须同步修改 3300 与
  4095（满量程用 4095 而非 4096，与 HAL 的右对齐计数一致）。
- 轮询超时 10 ms：单次转换远小于此值，超时只在 ADC 未就绪时
  触发；若超时频繁出现，检查 `HAL_ADC_Init` / 通道配置是否成功。
- 采样间隔 500 ms：演示节奏；实时控制场景应改用定时器触发或
  DMA 连续采集（见 `adc` 的 DMA 结构）。

### 预期输出与故障排查

预期输出：`adc-filtered ready` 后每 500 ms 打印 `adc=`（原始平均
计数）、`mv=`（换算毫伏）、`filtered_mv=`（滤波后毫伏），
`filtered_mv` 应比 `mv` 更平滑。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `adc=0` 恒定 | PA4 未接信号或 ADC 未启动 | 检查接线与 `HAL_ADC_Start` 返回值 |
| `mv` 恒为 3300 | 输入短接 3.3 V | 检查分压/传感器输出 |
| `filtered_mv` 不动 | 首次初始化后 `delta` 为 0 | 改变输入电压观察是否跟随 |
| 读数抖动大 | 采样时间过短或源阻抗高 | 增大采样时间、加输入电容 |
| 转换超时 | ADC 时钟/通道配置错误 | 核对 `adc_init` 与 `HAL_ADC_PollForConversion` 超时 |

硬件行为 INCONCLUSIVE：未烧录、未在真实输入上验证滤波效果。
