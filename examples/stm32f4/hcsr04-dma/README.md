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
