# f429-mnist

## Purpose

Run an INT8 MNIST-format digit inference pipeline on an STM32F429 (Cortex-M4): a 3x3 convolution with 4 filters, 2x2 max pooling, and a 676-to-10 dense layer over procedurally generated 28x28 test patterns, printing the predicted digit, confidence, and latency over USART2.

## Principle

The pipeline uses the CMSIS-NN `arm_convolve_s8` kernel for the convolution and plain C for pooling and the dense layer. Tensors use HWC layout. The input is a uint8 grayscale image converted to centered int8 (`pixel - 128`) so the convolution uses zero input and output offsets. The convolution uses stride 1, no padding, dilation 1, and a ReLU clamp of 0 to 127, producing a 26x26x4 int8 output. The 2x2 max pool reduces that to 13x13x4 (676 values). The dense layer accumulates int8 inputs and weights into int32 scores with int32 biases. The predicted digit is the argmax score and confidence is the top score minus the second-best score.

This instance is a downgrade from the originally planned TFLM INT8 plus CMSIS-NN design. No TFLM runtime and no trained MNIST model are present in the local SDK, so the firmware contains no TFLM code and no trained weights. All weights and biases are deterministic synthetic values generated at startup from a fixed xorshift32 seed (`0x12345678`), documented as demo weights rather than trained parameters. Accuracy on real MNIST data is unmeasured. USART2 runs at 115200 baud, 8N1, on PA2 (TX) and PA3 (RX) in alternate function AF7. Latency is measured with `HAL_GetTick()` around the inference call only. Output uses manual string and integer printing with no `printf` or `snprintf`.

## Wiring

No external devices are required.

| Signal | Pin | Notes |
| --- | --- | --- |
| USART2 TX | PA2 | AF7_USART2, 115200 8N1 |
| USART2 RX | PA3 | AF7_USART2, 115200 8N1 |
| Ground | GND | Common ground with the serial adapter |

## Expected Behavior

After reset the firmware prints `f429-mnist start` once, then repeats every second:

```text
pattern=5 predicted=<digit> confidence=<value> latency_ms=<value>
pattern=blank predicted=<digit> confidence=<value> latency_ms=<value>
```

The two patterns are generated in code: a stroke-based digit "5" and a blank image. With synthetic weights the predicted digit is a deterministic function of the generated weights and the pattern; it is not evidence of digit recognition accuracy. Latency is the `HAL_GetTick()` difference in milliseconds around convolution, pooling, and the dense layer.

## Build

```sh
cmake -S examples/stm32f4/f429-mnist -B build/f429-mnist -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4" && cmake --build build/f429-mnist
```

The build produces `build/f429-mnist/f429-mnist.elf`. The linker script is `examples/stm32f4/cmake/stm32f429.ld` (FLASH 2 MiB at 0x08000000, RAM 256 KiB at 0x20000000).

## Flash and Verify

Flashing is performed by the operator with their own probe; no flash step was run for this instance. After flashing, open a serial monitor at 115200 8N1 on the USART2 pins and confirm the startup line followed by repeating `pattern=5` and `pattern=blank` lines with numeric `predicted`, `confidence`, and `latency_ms` fields.

## Status

Build: VERIFIED in this session (cmake configure and build exit 0, zero warnings; `arm_convolve_s8` present in the ELF symbol table). Hardware verification was not run: status is hardware INCONCLUSIVE. Accuracy on real MNIST data is unmeasured because the weights are synthetic.

## 深度文档（Round 58）

### 原理

本页按 `run_inference` 的执行顺序展开。输入先逐像素中心化：`conv_input[i] = (int8_t)((int32_t)img[i] - 128)`，共
`IMG_W * IMG_H` 即784个值，范围落入 -128 至 127。卷积用 `arm_convolve_s8`，输入 dims 为`1x28x28x1`，滤波器
dims 为`4x3x3x1`，输出 dims 为`1x26x26x4`。`26 = 28 - 3 + 1` 由步长`stride.w/h = 1`、填充`padding.w/h = 0`、
膨胀`dilation.w/h = 1`决定。`input_offset` 与`output_offset` 均为 0，激活钳位为 `min = 0`、`max = 127`。

每通道重量化参数逐一写入`multipliers[4]`与`shifts[4]`：乘数全部是`0x40000000`，移位全部是`0`，再由
`quant_params`指向这两组数组。临时缓冲`ctx.buf` 指向`int16_t conv_scratch[32]`，`ctx.size`由
`arm_convolve_s8_get_buffer_size`按输入与滤波器 dims 计算，结果写入`conv_output`，共 `26 * 26 * 4` 即2704个
int8。

池化是手写 2x2 最大值：以 `(2 * oy, 2 * ox)` 为左上角遍历`dy` 与 `dx`的0至 1，取四值最大写入`pooled`，索引按
`(oy * POOL_W + ox) * CONV_CHANNELS + ch`排列，得到 `13x13x4`即676 个值。密集层对每个输出 `o` 以
`dense_biases[o]`起算，累加 676 项`pooled[k] * dense_weights[o * DENSE_IN + k]`，结果存入 `scores[o]`，
无激活函数。`report` 先用`HAL_GetTick()` 取`start`，调用推理后再取差值得到`elapsed`，随后扫描`scores` 维护
`best`与`second`：新最大值到来时旧 `best`降为 `second`，否则较大者更新`second`。`confidence` 打印
`scores[best] - scores[second]`，`predicted`打印 `best`。

权重由 `init_weights` 用xorshift32 生成，`rng_state`先固定为`0x12345678U`，`rng_next` 按左移 13、右移17、左移
5扰动状态。生成顺序固定为卷积权重`% 17 - 8`、卷积偏置`% 33 - 16`、密集权重`% 9 - 4`、密集偏置`% 65 - 32`。
主循环依次绘制 `make_digit_five`与`make_blank`，每轮`HAL_Delay(1000)`。数字5 由`fill_rect` 的五段矩形在`y` 与
`x`闭区间内写255 组成，空白图全为0。权重是合成演示值，没有训练模型。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | AF7_USART2，推挽，高速，115200 8N1 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH | 程序区 | 起始 `0x08000000`，长度 `0x00200000` 即 2 MiB |
| RAM | 数据区 | 起始 `0x20000000`，长度 `0x00040000` 即 256 KiB |

### 关键参数与调优

- 池化索引用 `CONV_OUT_W`做行跨距，`pooled` 用`POOL_W`做行跨距，两个宽度都不能互换，否则通道错位。
- `print_int` 处理负数时用 `-(value + 1) + 1U`取绝对值，避免`INT32_MIN`取负溢出。
- `latency_ms`只包住`run_inference`，不含绘图、打印与`HAL_Delay(1000)`。`HAL_GetTick()`的分辨率是 1ms。
- 密集权重共`10 * 676` 即 6760 个int8，池化输出共 676个 int8，卷积权重共36个 int8，缓冲尺寸由宏直接推导。
- 改乘数或移位会改变每通道输出的量化尺度，四通道目前共用同一对`0x40000000` 与 `0`。

### 预期输出与故障排查

预期输出：`f429-mnist start`，随后每秒两行：

```text
pattern=5 predicted=<0-9> confidence=<值> latency_ms=<值>
pattern=blank predicted=<0-9> confidence=<值> latency_ms=<值>
```

故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 串口无任何输出 | MSP 中 PA2 / PA3 未配 AF7_USART2，或波特率不为 115200 | 核对 `HAL_UART_MspInit` 与 `uart_init` |
| `predicted` 越出 0 至 9 | `best` 初始值或扫描范围被改 | 保持 `best = 0` 且扫描 `1` 至 9 |
| `confidence` 为 0 | 最高分与次高分并列，`best` 不在并列时更新 | 属于并列结果，检查 `scores` 分布 |
| `latency_ms` 长期为 0 | 推理在同一毫秒节拍内完成 | 用更细的计时器复测，1 ms 粒度下属预期 |
| 两种图案预测相同 | 合成权重对两种输入给出同一 argmax | 属于演示权重行为，另行评估精度 |

硬件行为 INCONCLUSIVE：未烧录、未验证 `arm_convolve_s8` 在F429 上的实际`latency_ms`、合成权重下`pattern=5` 与
`pattern=blank`的预测与置信度、以及 26x26x4 输出经 2x2 池化得到 13x13x4 的硬件行为。

## 深度文档（Round 60）

### 原理

本页讲输入合成与量化尺度。`make_digit_five` 先 `memset` 清零 `28x28` 图像，
再用 `fill_rect` 写五段矩形：顶横 `y=3..5, x=4..23`，左竖 `y=3..13, x=4..6`，
中横 `y=12..14, x=4..23`，右下竖 `y=13..23, x=20..22`，底横 `y=22..24, x=4..23`。
`fill_rect` 的 `y0..y1` 与 `x0..x1` 都是闭区间，写值为 `255U`。`make_blank`
只清零，整幅图为 0。

`run_inference` 先把像素中心化：`conv_input[i] = (int8_t)((int32_t)img[i] - 128)`。
`img` 为 `uint8_t`，减 128 后范围是 `-128..127`，正好落在 `int8_t` 内，不截断。
卷积用 `arm_convolve_s8`，每通道重量化参数固定为 `multipliers[i] = 0x40000000`、
`shifts[i] = 0`：`0x40000000 / 2^31 = 0.5`，即每通道输出乘以 0.5 再移位 0。
激活钳位 `min = 0`、`max = 127`，负值清零，输出只取非负半区。临时缓冲
`ctx.buf` 指向 `int16_t conv_scratch[32]`，`ctx.size` 由
`arm_convolve_s8_get_buffer_size` 按输入与滤波器 dims 计算。

池化是手写 2x2 最大值，密集层无激活：每个输出 `o` 以 `dense_biases[o]` 起算，
累加 676 项 `pooled[k] * dense_weights[o * DENSE_IN + k]`。`report` 先取
`HAL_GetTick()`，推理后取差值，扫描 `scores` 维护 `best` 与 `second`，
`confidence` 打印 `scores[best] - scores[second]`，`predicted` 打印 `best`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | AF7_USART2，推挽，高速，115200 8N1 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH | 程序区 | `0x08000000`，2 MiB |
| RAM | 数据区 | `0x20000000`，256 KiB |

### 关键参数与调优

- `IMG_W`/`IMG_H` 为 28，卷积核 `3x3`，步长 1、填充 0，输出 `26x26x4`；
  池化 `2x2` 得到 `13x13x4`，`DENSE_IN = 676`，`DENSE_OUT = 10`。
- `fill_rect` 的闭区间决定笔画粗细，改 `y1` 或 `x1` 会多写一行或一列，
  笔画重叠处仍是 `255U`，不叠加。
- 中心化减 128 后空白图全部是 `-128`，数字 5 的笔画是 `127`；激活钳位
  `min = 0` 会把空白区的卷积响应压向 0。
- `print_int` 处理负数用 `-(value + 1) + 1U` 取绝对值，避免 `INT32_MIN`
  取负溢出。`latency_ms` 只包住 `run_inference`，主循环每轮 `HAL_Delay(1000)`。

### 预期输出与故障排查

预期输出：`f429-mnist start`，随后每秒两行 `pattern=5 predicted=<0-9> confidence=<值> latency_ms=<值>`
与 `pattern=blank predicted=<0-9> confidence=<值> latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 两种图案预测相同 | 合成权重对两种输入给出同一 argmax | 属于演示权重行为，另行评估精度 |
| `confidence` 为 0 | 最高分与次高分并列，`best` 不在并列时更新 | 检查 `scores` 分布，确认并列 |
| `latency_ms` 长期为 0 | 推理在同一毫秒节拍内完成 | 用更细的计时器复测，1 ms 粒度下属预期 |
| `predicted` 越出 0 至 9 | `best` 初始值或扫描范围被改 | 保持 `best = 0` 且扫描 `1` 至 9 |
| 串口无任何输出 | PA2 / PA3 未配 AF7_USART2，或波特率不为 115200 | 核对 `HAL_UART_MspInit` 与 `uart_init` |

构建 VERIFIED（Round 57，本会话 cmake 配置与构建 exit 0，`arm_convolve_s8`
在 ELF 符号表中）。硬件行为 INCONCLUSIVE：未烧录、未验证像素中心化后
`conv_input` 的 `-128..127` 分布、乘数 `0x40000000` 与移位 `0` 的每通道
量化尺度、激活钳位 `0..127` 下 `pattern=5` 与 `pattern=blank` 的预测与
置信度的硬件行为。

## 深度文档（Round 61）

### 原理

本页讲静态缓冲复用与主循环重绘。所有张量都是文件作用域静态量：
`conv_input[784]`、`conv_output[2704]`、`pooled[676]`、
`conv_weights[36]`、`conv_biases[4]`、`dense_weights[6760]`、
`dense_biases[10]` 与 `int16_t conv_scratch[32]`。每次 `run_inference`
都把 `conv_input` 的 784 项与 `pooled` 的 676 项全部重写，
`report` 的 `scores[10]` 则是栈上局部量，只在一次报告内有效。
权重只在启动时由 `init_weights` 生成一次，之后不再改动。

`main` 先 `HAL_Init()`、`uart_init()`、`init_weights()`，打印
`f429-mnist start` 后进入循环：先 `make_digit_five(img)` 绘图并报告，
再 `make_blank(img)` 清图并报告，最后 `HAL_Delay(1000)`。
`img` 是 `main` 的栈上数组，两种图案共用同一块内存，每轮都重绘，
`make_digit_five` 与 `make_blank` 都先 `memset` 清零再写。
`print_int` 对负数用 `-(value + 1) + 1U` 取绝对值，避免 `INT32_MIN`
取负溢出；`print_uint` 用 `char buf[11]` 倒写。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |

### 关键参数与调优

- `IMG_W` / `IMG_H` 为 28，卷积输出 `26x26x4`，池化后 `13x13x4`；
  `DENSE_IN` 由 `POOL_W * POOL_H * CONV_CHANNELS` 推导为 676。
- `img` 每轮重绘。只绘一次会让 `pattern=blank` 报告仍用上轮的
  数字 5 残图，两种图案的预测不再区分输入。
- `conv_scratch[32]` 只是 `ctx.buf` 的临时工作区，`ctx.size` 由
  `arm_convolve_s8_get_buffer_size` 决定；缩短数组会让卷积越界。
- `report` 的 `latency_ms` 只包住 `run_inference`，绘图与打印
  都在计时之外。主循环节拍为 `HAL_Delay(1000)`。

### 预期输出与故障排查

预期输出：`f429-mnist start`，随后每秒两行
`pattern=5 predicted=<0-9> confidence=<值> latency_ms=<值>` 与
`pattern=blank predicted=<0-9> confidence=<值> latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 两种图案预测完全相同 | `img` 未重绘，`make_blank` 未清零 | 保持每次报告前先绘图或清零 |
| `predicted` 越出 0 至 9 | `best` 初始值或扫描范围被改 | 保持 `best = 0` 且扫描 `1` 至 9 |
| 负 `confidence` 打印错误 | `print_int` 未用 `-(value + 1) + 1U` 取绝对值 | 恢复该写法，避免 `INT32_MIN` 溢出 |
| 串口无任何输出 | PA2 / PA3 未配 AF7_USART2，或波特率不为 115200 | 核对 `HAL_UART_MspInit` 与 `uart_init` |
| `latency_ms` 长期为 0 | 推理在同一毫秒节拍内完成 | 用更细的计时器复测，1 ms 粒度下属预期 |

构建 VERIFIED（Round 57，本会话 cmake 配置与构建 exit 0，`arm_convolve_s8`
在 ELF 符号表中）。硬件行为 INCONCLUSIVE：未烧录、未验证静态张量在
连续两轮 `pattern=5` 与 `pattern=blank` 间被完整重写的硬件行为、
`img` 栈上重绘与 `conv_scratch[32]` 工作区边界、以及两种图案预测的硬件行为。

## 深度文档（Round 62）

### 原理

本页讲手写池化的下标算术与密集层累加范围。池化三重循环遍历
`oy` 0 至 12、`ox` 0 至 12、`ch` 0 至 3，先把左上角元素
`((2 * oy) * CONV_OUT_W + 2 * ox) * CONV_CHANNELS + ch` 记为 `best`，
再遍历 `dy`、`dx` 0 至 1，比较一律是严格 `>`，首个最大值胜出，
并列时保留先扫到的元素。写入位置是
`(oy * POOL_W + ox) * CONV_CHANNELS + ch`，即 2x2 窗口以步长 2 滑过
`26x26` 卷积输出，得到 `13x13x4` 的 `pooled`。密集层每个输出以
`dense_biases[o]` 起算，累加 676 项 `pooled[k] * dense_weights[o * DENSE_IN + k]`。
池化输入受激活钳位限制在 `0` 至 `127`，密集权重取 `-4` 至 `4`，
单项最大绝对值 508，676 项全取极值时总和约 343408，`int32_t` 累加器
有充足余量；偏置取 `-32` 至 `32`，不改变这个量级。`report` 的
`predicted` 直接打印 `best` 的整数值，`confidence` 打印
`scores[best] - scores[second]`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |

### 关键参数与调优

- 池化窗口 `2x2`、步长 2：`CONV_OUT_W` 为 26，`POOL_W` 为 13，
  `DENSE_IN = 13 * 13 * 4 = 676`，`DENSE_OUT` 为 10。
- `init_weights` 的取值范围：卷积权重 `-8` 至 `8`，卷积偏置 `-16` 至 `16`，
  密集权重 `-4` 至 `4`，密集偏置 `-32` 至 `32`；扩大密集权重范围会先
  影响累加量级而非结构。
- 池化比较用严格 `>`，`best` 初值取窗口左上角元素而非 0；改成 0 会让
  全零窗口仍可工作，但负值输入下语义会变。
- `scores` 是 `report` 栈上的 `int32_t[10]`，每次报告重新计算，
  不跨报告保留。

### 预期输出与故障排查

预期输出：`f429-mnist start`，随后每秒两行
`pattern=5 predicted=<0-9> confidence=<值> latency_ms=<值>` 与
`pattern=blank predicted=<0-9> confidence=<值> latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 相邻池化单元读到重叠窗口 | 步长写成 `oy` 而非 `2 * oy` | 恢复 `2 * oy` 与 `2 * ox` 的窗口起点 |
| 并列最大值取到最后一个 | 池化比较改成 `>=` | 恢复严格 `>`，保留先扫到的元素 |
| `pooled` 出现负值 | `best` 初值改成 0 而输入含负值 | 保持以窗口左上角元素为初值 |
| `confidence` 溢出或符号异常 | 密集权重范围被放大超出 `int32_t` 累加余量 | 核对 `-4` 至 `4` 的权重范围与 676 项累加 |

构建 VERIFIED（Round 57，本会话 cmake 配置与构建 exit 0，`arm_convolve_s8`
在 ELF 符号表中）。硬件行为 INCONCLUSIVE：未烧录、未验证 2x2 池化步长 2
的窗口覆盖、严格 `>` 下并列最大值选取、以及密集层 676 项 `int32_t`
累加在真实卷积输出下的硬件行为。

## 深度文档（Round 63）

### 原理

本页讲 CMSIS-NN 卷积调用的维度、工作区与量化参数。`run_inference`
先把图像量化为 `conv_input[i] = (int8_t)((int32_t)img[i] - 128)`，
灰度 `0` 至 `255` 映到 `-128` 至 `127`。维度固定为输入 `1x28x28x1`、
滤波器 `4x3x3x1`、偏置 `4x1x1x1`、输出 `1x26x26x4`。`conv_params`
取输入偏移与输出偏移 `0`、步长 `1`、填充 `0`、膨胀 `1`，激活钳位
`min = 0`、`max = 127`。每通道量化参数统一为 `multipliers[i] = 0x40000000`
、`shifts[i] = 0`，四个通道共用同一组值。工作区由
`ctx.buf = conv_scratch`、`ctx.size = arm_convolve_s8_get_buffer_size(&input_dims, &filter_dims)`
决定，`conv_scratch` 是 `int16_t[32]` 的文件作用域静态量；调用以
`(void)arm_convolve_s8(...)` 丢弃返回值，卷积失败时 `conv_output`
的残留值直接进入池化。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |

### 关键参数与调优

- `conv_scratch` 为 `int16_t[32]`，共 64 字节，`ctx.size` 由
  `arm_convolve_s8_get_buffer_size` 实时计算，数组缩短会让卷积
  越界写。
- 量化倍率 `0x40000000` 即 `2^30`，`shifts` 全为 `0`，四个通道
  不区分倍率；改倍率会整体缩放卷积输出再被激活钳位截断。
- 输入偏移与输出偏移均为 `0`，激活钳位 `0` 至 `127`；池化只
  看到非负值，负的卷积结果在卷积内已被钳到 `0`。
- `arm_convolve_s8` 返回值被 `(void)` 丢弃，没有错误分支，
  `conv_output` 的内容不做有效性检查。

### 预期输出与故障排查

预期输出：`f429-mnist start`，随后每秒两行
`pattern=5 predicted=<0-9> confidence=<值> latency_ms=<值>` 与
`pattern=blank predicted=<0-9> confidence=<值> latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 卷积输出全为 0 | 激活钳位 `min` 被改大，或倍率改小后结果被钳住 | 恢复 `min = 0`、`max = 127` 与 `0x40000000` 倍率 |
| 池化出现负值 | 激活钳位 `min` 改成负值 | 恢复 `min = 0`，卷积输出只保留非负 |
| 输出尺寸错位 | 步长或填充被改动，输出不再是 `26x26` | 恢复步长 `1`、填充 `0`、膨胀 `1` |
| 卷积失败后仍有预测 | `arm_convolve_s8` 返回值被 `(void)` 丢弃 | 核对 `ctx.size` 与 `conv_scratch[32]` 的工作区边界 |

构建 VERIFIED（Round 57）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `arm_convolve_s8` 在 `conv_scratch[32]` 工作区内的硬件行为、统一倍率 `0x40000000` 与 `shifts = 0` 下的卷积输出、以及返回值被丢弃时失败路径的硬件行为。

## 深度文档（Round 64）

### 原理

本页讲合成权重的取值范围、密集层输入维度的推导与手工画图。
`init_weights` 用四种取模填充：卷积权重 `rng_next() % 17U - 8`
落在 `-8` 至 `8`，卷积偏置 `% 33U - 16` 落在 `-16` 至 `16`，
密集权重 `% 9U - 4` 落在 `-4` 至 `4`，密集偏置 `% 65U - 32`
落在 `-32` 至 `32`。条数分别是卷积 `4 * 3 * 3 = 36`、卷积
偏置 `4`、密集 `10 * 676 = 6760`、密集偏置 `10`。

`DENSE_IN` 由 `#define DENSE_IN (POOL_W * POOL_H * CONV_CHANNELS)`
推导，`13 * 13 * 4 = 676`，与池化输出 `pooled[676]` 的大小
一致。`make_digit_five` 先 `memset` 清零，再用五个
`fill_rect` 画出数字 `5`：上横 `(3, 5, 4, 23)`、左竖
`(3, 13, 4, 6)`、中横 `(12, 14, 4, 23)`、右下竖
`(13, 23, 20, 22)`、下横 `(22, 24, 4, 23)`。`fill_rect` 的
上下左右界都闭区间，写 `255U` 到 `img[y * IMG_W + x]`。
密集层以 `dense_biases[o]` 起算，用 `int32_t` 累加 676 项
`(int32_t)pooled[k] * (int32_t)dense_weights[...]`，无饱和处理。

`print_int` 对负值先发 `-`，再用
`print_uint((uint32_t)(-(value + 1)) + 1U)` 打印绝对值，
先加 1 再取反，避免直接取 `INT32_MIN` 的相反数溢出。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |

### 关键参数与调优

- 四种范围的取模数与偏移成对出现：`17/8`、`33/16`、`9/4`、
  `65/32`；只改其一会让范围偏向一侧而非对称。
- `DENSE_IN` 必须等于 `POOL_W * POOL_H * CONV_CHANNELS`，
  改池化尺寸时 `dense_weights` 的条数要同步，否则密集层
  读到未初始化的权重。
- `fill_rect` 的界是闭区间，`(3, 5, 4, 23)` 实际画 3 行
  20 列；把 `y <= y1` 改成 `y < y1` 会让每条笔画少一行。
- 密集累加用 `int32_t`，676 项最大绝对值约为
  `676 * 127 * 4 = 343808` 加偏置 `32`，远离 `int32_t`
  上限；权重范围放大后要重新核算这个余量。
- 代码没有 `SystemClock_Config`，时钟沿用 `HAL_Init` 默认。

### 预期输出与故障排查

预期输出：`f429-mnist start`，随后每秒两行
`pattern=5 predicted=<0-9> confidence=<值> latency_ms=<值>` 与
`pattern=blank predicted=<0-9> confidence=<值> latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 权重分布偏向正值 | 取模数改大而偏移未同步 | 恢复 `17/8`、`33/16`、`9/4`、`65/32` 配对 |
| 数字 `5` 笔画缺行 | `fill_rect` 的界改成开区间 | 恢复 `y <= y1` 与 `x <= x1` |
| 密集分值异常大 | `DENSE_IN` 与 `pooled` 大小不一致 | 保持 `13 * 13 * 4 = 676` 的推导 |
| 负分打印错误 | `print_int` 改成直接取 `-value` | 恢复 `-(value + 1)` 加 1 的写法 |
| 两次烧录预测不同 | 种子或填充顺序被改动 | 恢复固定种子与四段填充顺序 |

构建 VERIFIED（Round 57）。
硬件行为 INCONCLUSIVE：未烧录、未验证四种合成权重范围下卷积与密集层输出的硬件行为、`make_digit_five` 五段矩形几何在真实卷积下的硬件行为、以及 `print_int` 对 `INT32_MIN` 边界的打印。

## 深度文档（Round 65）

### 原理

本页讲 CMSIS-NN 的量化参数、卷积暂存区与池化索引。
`conv_params` 的输入偏移与输出偏移都为 0，步长 1，
填充 0，膨胀 1，激活钳位为 `0` 至 `127`。每个通道的
量化参数相同：`multipliers[i] = 0x40000000`、`shifts[i] = 0`，
共 `CONV_CHANNELS` 组，`quant_params` 指向这两个
栈上数组。`ctx.buf` 指向静态 `conv_scratch[32]`，类型
`int16_t`；`ctx.size` 由
`arm_convolve_s8_get_buffer_size(&input_dims, &filter_dims)`
求得，代码不校验该值是否不超过 32 个元素。

输入转换把每个像素减 128：`0` 变 `-128`，`255` 变
`127`。全零的 `blank` 图因此是均匀的 `-128` 字段，
不是零输入。`conv_output` 按 HWC 索引
`((y * CONV_OUT_W + x) * CONV_CHANNELS + ch)`。
池化以 `2 * oy`、`2 * ox` 为锚点取 2x2 块，先用
`(0, 0)` 元素作初值，再遍历四个偏移，`(0, 0)` 会被
重复读一次，结果不变。`make_digit_five` 的五段矩形
互相重叠，去重后共 `219` 个像素；矩形写 `255U` 是
幂等的，绘制顺序不影响结果。`report` 先算推理再
打印，`latency_ms` 只围住 `run_inference`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 时钟，不配引脚 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |

### 关键参数与调优

- `multipliers` 与 `shifts` 是栈上数组，长度由
  `CONV_CHANNELS` 决定；改通道数时数组长度随之
  变化，量化参数仍取同一对值。
- `conv_scratch[32]` 的容量没有断言；通道数或核
  尺寸改变后，要重新核对
  `arm_convolve_s8_get_buffer_size` 的返回值。
- 权重填充顺序固定为卷积权重、卷积偏置、密集
  权重、密集偏置，共 `36 + 4 + 6760 + 10` 个随机数。
- `print_int` 对负值用 `-(value + 1)` 加 1 打印
  绝对值，`INT32_MIN` 不会溢出。

### 预期输出与故障排查

预期输出：`f429-mnist start`，随后每秒两行
`pattern=5 predicted=<0-9> confidence=<值> latency_ms=<值>` 与
`pattern=blank predicted=<0-9> confidence=<值> latency_ms=<值>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 改通道数后卷积结果异常 | `conv_scratch[32]` 未重新核对 | 核对 `arm_convolve_s8_get_buffer_size` 的返回值 |
| 池化输出整体错位 | HWC 索引的通道步长写错 | 恢复 `((y * CONV_OUT_W + x) * CONV_CHANNELS + ch)` |
| `blank` 与 `5` 预测相同 | `blank` 是均匀 `-128` 字段，合成权重下分值接近 | 知晓该行为属于演示权重，不代表识别能力 |
| 填充顺序改动后预测变化 | 单条随机数状态流错位 | 恢复四段固定填充顺序 |

构建 VERIFIED（Round 57）。
硬件行为 INCONCLUSIVE：未烧录、未验证全部通道共用 `0x40000000` 与 `0` 的量化参数下卷积输出的硬件行为、`conv_scratch[32]` 容量在当前核尺寸下的硬件行为、以及 `blank` 均匀 `-128` 输入的硬件行为。

## 深度文档（Round 66）

### 原理

本页讲合成权重的取值范围、整数打印的极值
处理与两张测试图的生成方式。`init_weights` 用
同一条 xorshift32 状态流（种子 `0x12345678U`）
依次填充四组数组，共抽取 `36 + 4 + 6760 + 10 =
6810` 个随机数：`conv_weights` 取 `rng % 17 - 8`
（`-8` 至 `8`），`conv_biases` 取 `rng % 33 - 16`
（`-16` 至 `16`），`dense_weights` 取 `rng % 9 - 4`
（`-4` 至 `4`），`dense_biases` 取 `rng % 65 - 32`
（`-32` 至 `32`）。这些是演示权重，预测结果
只反映固定种子与固定填充顺序下的确定性输出。

`make_digit_five` 用五个 `fill_rect` 段拼出
28x28 的粗体数字 `5`，段内像素写 `255U`；
`make_blank` 全清零。两图进入 `run_inference`
后都先逐像素减 128，`blank` 因此是均匀的
`-128` 字段。`print_int` 处理负数时用
`-(value + 1) + 1U` 的写法绕开 `INT32_MIN` 的
取反溢出；`report` 用同一套严格大于 argmax，
`confidence` 为最高分减第二名。计时只围住
`run_inference`，主循环每秒各跑一次 `5` 与
`blank`。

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

- 权重范围由 `rng % N - offset` 决定：卷积
  权重 `±8`、密集权重 `±4`，偏置范围各不相同；
  改动任一模数都会改变全部后续抽取与预测。
- 池化是 2x2 不重叠最大值，`POOL_W = 13`、
  `POOL_H = 13`，输出 `13 * 13 * 4 = 676` 个
  值；改动池化尺寸时 `DENSE_IN` 随之变化，
  `dense_weights` 与 `dense_biases` 的长度
  必须同步。
- 卷积参数固定为步长 1、填充 0、膨胀 1，
  激活钳位 `0` 至 `127`，四通道共用乘数
  `0x40000000`、移位 `0`；换真实训练权重时
  量化参数与偏置必须按训练结果重算。
- `latency_ms` 分辨率为 1 ms；卷积、池化与
  密集层都在计时范围内，打印不在。

### 预期输出与故障排查

预期输出：`f429-mnist start` 后每秒打印两行，
`pattern=5 predicted=<0..9> confidence=<整数>
latency_ms=<整数毫秒>` 与
`pattern=blank predicted=<0..9> confidence=<整数>
latency_ms=<整数毫秒>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 两图预测相同或恒为同一数字 | 合成权重未训练，预测只反映种子 | 以确定性输出为准，不作为识别准确率证据 |
| `confidence` 为 0 | 最高分与第二名并列 | 严格大于比较保留先出现者，知晓并列时置信度为 0 |
| `latency_ms` 恒为 0 | 卷积与密集层耗时小于 1 ms | 以 1 ms 分辨率理解该值，改动核尺寸后重新采样 |
| 串口无输出 | PA2 未接串口适配器 TX 或波特率不符 | 确认 115200 8N1 与共地，检查 `HAL_UART_MspInit` 的 AF7 配置 |
| 改动 `CONV_CHANNELS` 后链接或运行异常 | `conv_output`、`pooled`、`DENSE_IN` 与权重长度联动 | 同步改动全部派生尺寸后再构建 |

构建 VERIFIED（Round 57）。
硬件行为 INCONCLUSIVE：未烧录、未验证合成权重范围下卷积与密集层输出的硬件行为、`print_int` 极值路径的串口打印、以及 `blank` 均匀 `-128` 输入的硬件行为。

## 深度文档（Round 67）

### 原理

本页讲量化参数的取舍、池化
索引的布局与 CMSIS-NN 的
调用边界。`run_inference` 先
把图像逐像素减 128 转
`int8_t`，范围 `-128` 至
`127`。卷积参数为步长 1、
填充 0、膨胀 1，输入与输出
偏移都为 0，激活钳位
`0` 至 `127`。四通道的
`quant_params` 共用乘数
`0x40000000`、移位 `0`，
即每通道量化比例一致。
`ctx.buf` 指向静态
`conv_scratch[32]`，`ctx.size`
取自 `arm_convolve_s8_get_buffer_size`，
返回值与 32 元素的容量不做
比较。`arm_convolve_s8` 返回
值也不检查。

池化手工实现 2x2 不重叠
最大值，输出布局为 HWC：
`pooled[(oy * POOL_W + ox) * CONV_CHANNELS + ch]`，
取自 `conv_output[((2 * oy + dy) * CONV_OUT_W + 2 * ox + dx) * CONV_CHANNELS + ch]`。
密集层从 `dense_biases[o]`
起累加 `pooled[k] * dense_weights[o * DENSE_IN + k]`，
不走 CMSIS-NN 的密集层
函数。`CMakeLists.txt` 只
链接三个 CMSIS-NN 源文件
`arm_convolve_s8.c`、
`arm_nn_mat_mult_kernel_s8_s16.c`、
`arm_q7_to_q15_with_offset.c`。

`make_digit_five` 用五个
`fill_rect` 拼粗体 `5`：
顶栏行 3 至 5、左竖行 3 至
13、中间栏行 12 至 14、
右竖行 13 至 23、底栏行
22 至 24。`make_blank` 全
清零，减 128 后是均匀的
`-128` 字段。`init_weights`
按 `conv_weights`、
`conv_biases`、`dense_weights`、
`dense_biases` 顺序抽取，
密集权重 6760 个占绝大部分。
`report` 一行打印
`pattern=`、`predicted=`、
`confidence=`、`latency_ms=`；
引脚配置同样只在
`HAL_UART_MspInit` 里。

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

- 四通道共用同一乘数与移位，
  换真实训练权重时必须按
  每通道量化参数重算。
- `conv_scratch` 固定 32 个
  `int16_t`；改核尺寸或通道
  数后先核对
  `arm_convolve_s8_get_buffer_size`
  的返回值是否超过容量。
- 池化与密集层手写，改
  `POOL_W`、`POOL_H` 时
  `DENSE_IN` 与权重长度
  必须同步。
- `HAL_UART_Init` 的返回值
  不检查，发送用
  `HAL_MAX_DELAY` 阻塞。

### 预期输出与故障排查

预期输出：`f429-mnist start` 后
每约 1 秒两行，`pattern=5`
与 `pattern=blank` 各一行，
含 `predicted=<0..9>`、
`confidence=<整数>`、
`latency_ms=<整数毫秒>`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 改通道数后输出错乱 | `conv_output`、`pooled`、`DENSE_IN` 与权重长度未同步 | 同步改动全部派生尺寸后再构建 |
| `blank` 与 `5` 预测完全相同 | 均匀 `-128` 输入下卷积输出被激活钳位压平 | 以合成权重下的确定性输出为准，检查钳位 `0` 至 `127` |
| 串口无输出 | PA2/PA3 只在 MSP 配置 | 检查 MSP 的 AF7_USART2 配置与 115200 8N1 |
| 链接缺 CMSIS-NN 符号 | `CMakeLists.txt` 只列三个源文件 | 确认三个源文件路径与 `STM32_HAL_PATH` |

构建 VERIFIED（Round 57）。
硬件行为 INCONCLUSIVE：未烧录、未验证共用量化乘数下卷积输出的硬件行为、`conv_scratch` 容量未校验时卷积的硬件行为、以及手写池化 HWC 索引的硬件行为。
## 深度文档（Round 68）

### 原理

本页讲输入量化偏移、
池化种子与密集层累加
的界限。`run_inference`
先把每个像素减 128
转 `int8_t`：255 映射
为 127，0 映射为
-128，映射不对称，
因为 `int8_t` 下界比
上界多 1。`make_blank`
全清零后得到均匀的
-128 字段。卷积激活
钳位为 0 至 127，负
的卷积结果被钳为 0，
正的超过 127 被钳为
127。

池化先把 `best` 种子
为窗口左上角元素
`(2 * oy, 2 * ox)`，再
遍历 `dy`、`dx` 两个
方向的 2x2 窗口，其中
`(0, 0)` 被重复比较
一次，结果不变。密集
层从 `dense_biases[o]`
起累加 `pooled[k] *
dense_weights[o * DENSE_IN + k]`，
`pooled` 与权重均为
`int8_t`，乘积先转
`int32_t` 再累加。界限：
`|pooled| <= 127`，权重
范围 -4 至 4，6760 项
累加绝对值不超过
6760 * 127 * 4 = 3434080，
加偏置后不超过 3434112，
远小于 `int32_t` 上限。
卷积 26x26x4 个输出
每点 9 个乘加，共
24336 次乘加。

`report` 的选优与
`f429-chars` 相同：严格
大于才替换 `best`，
`confidence` 为最高分
与次高分的整数差，
并列时为 0。`print_int`
被 `best`（0 至 9）与
差值（非负）调用，
负号分支在本例中不
触发。`latency_ms` 只
覆盖 `run_inference`，
含量化、卷积、池化与
密集层，不含
`make_digit_five`、
`make_blank` 与打印。
静态 `int8_t` 缓冲共
10960 字节，含
`conv_input` 784、
`conv_output` 2704、
`pooled` 676、`conv_weights`
36 与 `dense_weights`
6760。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `HAL_UART_MspInit` 配 AF7_USART2，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上；只配置，未使用 |
| 器件 | STM32F429 | `STM32F429xx`，链接脚本 `stm32f429.ld`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |
| 时钟 | 系统时钟 | 无 `SystemClock_Config`，`HAL_Init` 默认时钟 |

### 关键参数与调优

- 量化减 128 后 0 映
  射为 -128，空白图
  不是零输入；换
  中心值时同步改
  输入偏移与权重
  期望。
- 密集层累加用 `int32_t`，
  界限 3434112 远低于
  上限；改通道数或
  池化尺寸时重算
  `DENSE_IN` 乘项上界。
- `confidence` 为整数
  分差，并列时为 0；
  勿按概率解读。
- `latency_ms` 口径只
  含 `run_inference`；
  图形生成不在内。

### 预期输出与故障排查

预期输出：`f429-mnist start` 后
每约 1 秒两行，`pattern=5`
与 `pattern=blank` 各一行，
含 `predicted=<0..9>`、
`confidence=<整数>`、
`latency_ms=<整数毫秒>`。
`confidence` 为 0 表示
最高分并列。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `confidence` 为 0 | 最高分并列，`best` 取先出现者 | 以并列为正常结果，勿改选优条件 |
| `blank` 与 `5` 预测相同 | 均匀 -128 输入经钳位后输出趋同 | 检查量化偏移与激活钳位是否仍为 0 至 127 |
| 密集层结果溢出 | 改尺寸后累加界限超出 `int32_t` | 按新 `DENSE_IN` 重算上界 |
| `latency_ms` 含图形生成时间 | 测量口径被改到 `report` 之外 | 恢复 `HAL_GetTick` 在 `run_inference` 前后 |

构建 VERIFIED（Round 57）。
硬件行为 INCONCLUSIVE：未烧录、未验证量化偏移在真实 CMSIS-NN 卷积下的硬件行为、密集层累加界限在真实权重下的硬件行为、以及耗时口径在真实 tick 下的硬件行为。

## 深度文档（Round 69）

### 原理

本页讲输入图像的生成、量化与流水线尺寸。`make_digit_five` 用五个矩形把 28x28 图像画成一个笔画数字 5，白色像素为 255，背景为 0，两个矩形重叠处只计一次，合成后白色像素共 219 个。`make_blank` 把整幅图清零。`run_inference` 先把每个像素减 128 转成 `int8_t`，255 变为 127，0 变为 -128，空白图因此变成均匀的 -128 字段。卷积用 CMSIS-NN 的 `arm_convolve_s8`，3x3 卷积核、4 个通道、步长 1、无填充，输出 26x26x4；2x2 最大池化后为 13x13x4，共 676 个值，密集层把 676 个值映射到 10 个分数。

四个通道共用同一组量化参数：`multipliers[i]` 全部为 `0x40000000`，`shifts[i]` 全部为 0，通道之间没有各自的缩放差异。激活钳位为 0 至 127。`predicted` 是 10 个分数中最大的下标，`confidence` 是最高分与次高分的差。权重由固定种子 `0x12345678U` 生成，共 6810 次随机抽取，属合成值而非训练值，预测对真实数字的意义未验证。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 器件 | STM32F429 | `STM32F429xx`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB（`stm32f429.ld`） |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

引脚配置全部在 `stm32f4xx_hal_msp.c` 的 `HAL_UART_MspInit` 中完成。构建链接三个 CMSIS-NN 源文件：`arm_convolve_s8.c`、`arm_nn_mat_mult_kernel_s8_s16.c`、`arm_q7_to_q15_with_offset.c`。八个实例中没有 `SystemClock_Config`，时钟取 `HAL_Init` 的复位默认值。

### 关键参数与调优

- 尺寸由宏链推导：`CONV_OUT_W = IMG_W - 2`，`POOL_W = CONV_OUT_W / 2`，`DENSE_IN = POOL_W * POOL_H * CONV_CHANNELS`，当前为 676。改 `IMG_W` 或 `IMG_H` 时要同步检查 `fill_rect` 的坐标范围与 `conv_scratch[32]` 的容量，`arm_convolve_s8_get_buffer_size` 的返回值在代码中未做上限检查。
- 权重范围由抽取模数决定：卷积权重 -8 至 8，卷积偏置 -16 至 16，密集权重 -4 至 4，密集偏置 -32 至 32；放宽模数会同时放宽密集层累加的界限。
- `conv_params.activation.min` 与 `max` 是 0 与 127，改钳位范围会改变池化输入的分布。
- `HAL_Delay(1000)` 决定两轮报告之间的间隔；`latency_ms` 只覆盖 `run_inference`，不含图像生成与打印。

### 预期输出与故障排查

预期输出：先打印一次 `f429-mnist start`，随后每轮打印 `pattern=5 predicted=D confidence=C latency_ms=M` 与 `pattern=blank predicted=D confidence=C latency_ms=M`，间隔约 1 秒。`predicted` 为 0 至 9 的整数，`confidence` 为非负整数，`latency_ms` 为非负整数。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 两轮预测每次复位都相同 | 权重由固定种子生成，图像在代码中生成 | 属预期行为；要变化需改种子或图像 |
| `5` 与 `blank` 预测相同 | 合成权重未训练，两幅图的分数排序可以相同 | 属预期限制，本例只演示流水线 |
| `latency_ms=0` | 推理耗时小于 1 ms tick 分辨率 | 以 1 ms 为分辨率理解，勿当作零耗时 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |
| 改图像尺寸后卷积异常 | `conv_scratch[32]` 容量未随尺寸复核 | 先确认所需缓冲大小，再改数组尺寸 |

构建 VERIFIED（Round 57）。
硬件行为 INCONCLUSIVE：未烧录、未验证合成图像与合成权重在真实 CMSIS-NN 卷积下的硬件行为、池化与密集层读数的硬件行为、以及尺寸改动后的硬件行为。

## 深度文档（Round 70）

### 原理

本页讲量化偏移的不对称、钳位对池化的影响与密集层累加的界限。`run_inference` 先把每个像素减 128 转成 `int8_t`：255 变为 127，0 变为 -128，空白图因此变成均匀的 -128 字段，白色与黑色离零的距离差 1。卷积用 CMSIS-NN 的 `arm_convolve_s8`，3x3 卷积核、4 个通道、步长 1、无填充，输出 26x26x4；激活钳位为 0 至 127，负的卷积结果在池化之前被钳成 0，池化看到的都是非负值。2x2 最大池化把输出缩到 13x13x4，共 676 个值，第一个池化格的种子取 `conv_output` 的左上格，随后双循环又把同一格算一遍，最大值不受重复计算影响。

密集层对每个输出累加 `dense_biases[o]` 加上 676 项 `pooled[k] * dense_weights[o*676 + k]`。`pooled` 的值在 0 至 127 之间，密集权重在 -4 至 4 之间，单项绝对值最大为 508，676 项之和的绝对值最大为 343408，加偏置 32 的界限为 343440，远小于 `int32_t` 的上限，累加不会溢出。`print_int` 对负数用 `-(value + 1) + 1` 取绝对值，避免 `INT32_MIN` 取负溢出。`fill_rect` 的上下左右界都包含端点，五个矩形画出数字 5。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 器件 | STM32F429 | `STM32F429xx`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB（`stm32f429.ld`） |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

引脚配置全部在 `stm32f4xx_hal_msp.c` 的 `HAL_UART_MspInit` 中完成。构建链接三个 CMSIS-NN 源文件：`arm_convolve_s8.c`、`arm_nn_mat_mult_kernel_s8_s16.c`、`arm_q7_to_q15_with_offset.c`。八个实例中没有 `SystemClock_Config`，时钟取 `HAL_Init` 的复位默认值。

### 关键参数与调优

- 四个通道共用同一组量化参数：`multipliers[i]` 全部为 `0x40000000`，`shifts[i]` 全部为 0，通道之间没有各自的缩放差异；改某个通道的乘子只影响该通道的再量化。
- `conv_scratch` 为 32 个 `int16_t`，共 64 字节；`ctx.size` 取 `arm_convolve_s8_get_buffer_size` 的返回值，代码未检查它是否超过 64 字节。
- 权重范围由抽取模数决定：卷积权重 -8 至 8，卷积偏置 -16 至 16，密集权重 -4 至 4，密集偏置 -32 至 32；放宽密集权重模数时按 676 项累加重新核对 `int32_t` 界限。
- 图像缓冲 `img` 为栈上 784 字节数组；`HAL_Delay(1000)` 决定两轮报告间隔，`latency_ms` 只覆盖 `run_inference`。

### 预期输出与故障排查

预期输出：先打印一次 `f429-mnist start`，随后每轮打印 `pattern=5 predicted=D confidence=C latency_ms=M` 与 `pattern=blank predicted=D confidence=C latency_ms=M`，间隔约 1 秒。`predicted` 为 0 至 9 的整数，`confidence` 为非负整数，`latency_ms` 为非负整数。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `5` 与 `blank` 预测相同 | 合成权重未训练，两幅图的分数排序可以相同 | 属预期限制，本例只演示流水线 |
| `latency_ms=0` | 推理耗时小于 1 ms tick 分辨率 | 以 1 ms 为分辨率理解，勿当作零耗时 |
| 改图像尺寸后卷积异常 | `conv_scratch[32]` 容量未随尺寸复核 | 先确认所需缓冲大小，再改数组尺寸 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 57）。
硬件行为 INCONCLUSIVE：未烧录、未验证量化偏移与钳位在真实 CMSIS-NN 卷积下的硬件行为、密集层累加读数的硬件行为、以及缓冲尺寸改动后的硬件行为。

## 深度文档（Round 71）

### 原理

本页讲池化平铺、报告时序与权重抽取顺序。卷积输出为 26×26×4，2×2 最大池化窗口恰好平铺 26×26：26 除以 2 得 13，无重叠、无余数，13×13×4 共 676 个池化值与 `DENSE_IN` 一致。池化循环对每个窗口先取左上格作种子，再用 `dy`、`dx` 双循环扫全部 4 格，左上格被读两次，最大值不受重复影响。`report` 与 `f429-chars` 的时序相反：先取 `start`，再跑 `run_inference`，取差值并做 argmax，最后才打印 `pattern=` 行。`latency_ms` 因此只覆盖推理与 argmax，不含任何打印。`make_blank` 只把 784 个像素清零，`conv_input` 全部变为 -128，输入是一个均匀常数场，卷积输出与密集分数对空白图恒定，预测结果每轮相同。

`init_weights` 以 `0x12345678U` 播种，与 `f429-chars` 同种子，但抽取顺序与模数不同：先 36 个卷积权重取 `rng_next() % 17U - 8`，范围 -8 至 8；再 4 个卷积偏置取 `% 33U - 16`，范围 -16 至 16；再 6760 个密集权重取 `% 9U - 4`，范围 -4 至 4；最后 10 个密集偏置取 `% 65U - 32`，范围 -32 至 32。共 6810 次抽取。模数不同使同种子产生不同序列，两个实例的权重互不相同。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 器件 | STM32F429 | `STM32F429xx`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB（`stm32f429.ld`） |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。链接只含 `arm_convolve_s8` 与 `arm_nn_mat_mult_kernel_s8_s16` 两个 CMSIS-NN 源文件，池化与密集层为手写 C。

### 关键参数与调优

- 池化窗口 2×2 依赖输出边长为偶数；改卷积核或步长使边长变奇数时，最后一行或最后一列会被池化循环漏读。
- `report` 先算后打，`latency_ms` 不含打印；要测端到端时间需把打印也包进计时区间。
- 权重抽取顺序固定：调换 `init_weights` 中四组填充的次序会让全部权重错位，预测随之改变。
- 空白图的预测是常数场输入的确定结果，不是缺省输出；要验证密集层需用非均匀输入。

### 预期输出与故障排查

预期输出：先打印一次 `f429-mnist start`，随后每轮打印 `pattern=5 predicted=N confidence=C latency_ms=M` 与 `pattern=blank predicted=N confidence=C latency_ms=M`，间隔约 1 秒。空白图每轮预测相同。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 空白图预测每轮变化 | 权重或输入被改动，输入不再是均匀常数场 | 复核 `make_blank` 与 `init_weights` 顺序 |
| `latency_ms` 随打印长度变化 | 计时区间被改到包含打印 | 按 `report` 的先算后打复核 `start` 与差值位置 |
| 改步长后池化结果错位 | 输出边长变奇数，窗口平铺不再整除 | 先确认边长为偶数，再改步长 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 71，`arm-none-eabi-size`：text 38464，data 9，bss 12188，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证池化平铺与报告时序在真实 CMSIS-NN 卷积下的硬件行为。

## 深度文档（Round 72）

### 原理

本页讲数字 5 的矩形几何、输入偏移的不对称与激活钳位。`make_digit_five` 先 `memset` 清零 784 个像素，再用 `fill_rect` 画 5 个矩形，循环条件是 `y <= y1`、`x <= x1`，两端都包含。5 个矩形的像素数依次为 3×20 = 60、11×3 = 33、3×20 = 60、11×3 = 33、3×20 = 60，合计 246；相邻矩形在拐角重叠，27 个像素被写两次，写入值都是 255，重写不改变结果，实际点亮的并集为 219 个像素。`run_inference` 把像素转成 `int8_t` 时做 `(int32_t)img[i] - 128`：255 映射为 127，0 映射为 -128，输入范围 -128 至 127 不对称，空白图的全部像素都是 -128。卷积激活钳位为 `min = 0`、`max = 127`，负的累加结果被钳到 0，所以 `conv_output` 恒在 [0, 127] 内，2×2 最大池化的结果也恒非负，密集层输入全部非负。4 个通道的量化参数取同样的 `multipliers[i] = 0x40000000`、`shifts[i] = 0`，名为逐通道，取值却统一。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 器件 | STM32F429 | `STM32F429xx`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB（`stm32f429.ld`） |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。`img` 是 `main` 的栈上 `uint8_t[784]`，每轮重新生成；`conv_input`、`conv_output`、`pooled` 是文件作用域静态量。链接只含 `arm_convolve_s8` 与 `arm_nn_mat_mult_kernel_s8_s16` 两个 CMSIS-NN 源文件，池化与密集层为手写 C。

### 关键参数与调优

- `fill_rect` 的上下界都包含：改矩形坐标时像素数按 `(y1 - y0 + 1) * (x1 - x0 + 1)` 计算，画错一格并集就不再是 219。
- 输入偏移 -128 使 0 像素落到 `int8_t` 最小值：改偏移会同时改变卷积累加与激活钳位的命中率。
- 激活 `min = 0` 决定池化输入恒非负：放开下限后池化种子与最大值比较需重新核对负值路径。
- 4 个通道的量化乘子与移位完全相同：要逐通道调量化需先按通道分别标定，不能共用一组参数。

### 预期输出与故障排查

预期输出：先打印一次 `f429-mnist start`，随后每轮打印 `pattern=5 predicted=N confidence=C latency_ms=M` 与 `pattern=blank predicted=N confidence=C latency_ms=M`，间隔约 1 秒。数字 5 的预测由 219 个点亮像素决定，空白图每轮预测相同。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 数字 5 的形状错位一格 | `fill_rect` 上下界包含性被改动 | 按 `y <= y1`、`x <= x1` 复核 5 个矩形的坐标 |
| 池化结果出现负值 | 激活 `min` 被改成负数 | 恢复 `activation.min = 0`，再核对池化输入范围 |
| 改量化后预测整体漂移 | 4 个通道的乘子被设成不同值 | 对照 `multipliers` 与 `shifts` 的统一取值复核 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 72，`arm-none-eabi-size`：text 38464，data 9，bss 12188，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证数字 5 矩形几何与激活钳位在真实 CMSIS-NN 卷积下的硬件行为。

## 深度文档（Round 73）

### 原理

本页讲受控对照：权重只初始化一次，两种图案共用同一条推理路径。`init_weights` 在主循环之前只调用一次，`rng_state` 固定为 `0x12345678U`，按卷积权重（36 个，`rng_next() % 17U - 8`，范围 -8 至 8）、卷积偏置（4 个，`% 33U - 16`，范围 -16 至 16）、密集权重（6760 个，`% 9U - 4`，范围 -4 至 4）、密集偏置（10 个，`% 65U - 32`，范围 -32 至 32）的顺序共抽取 6810 次。四组模数不同，权重分布的宽度因此不同，密集层偏置的取值范围最宽。主循环每轮只重绘 `img`：先 `make_digit_five` 再 `report("5", ...)`，随后 `make_blank` 再 `report("blank", ...)`，两个图案走完全相同的 `run_inference`，权重在两轮之间不重抽，差异只来自输入。画图函数 `fill_rect` 的参数顺序是 `(y0, y1, x0, x1)` 的 y 在前、x 在后，`make_digit_five` 的五个矩形按行范围再按列范围给出，写反 x 与 y 会把数字 5 转置成横置形状。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| 器件 | STM32F429 | `STM32F429xx`，启动文件 `startup_stm32f429xx.s` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB（`stm32f429.ld`） |
| 串口 | 调试输出 | 115200 8N1，无流控，阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。`img` 是 `main` 的栈上 `uint8_t[784]`，每轮重新生成；`conv_input`、`conv_output`、`pooled` 是文件作用域静态量。链接只含 `arm_convolve_s8` 与 `arm_nn_mat_mult_kernel_s8_s16` 两个 CMSIS-NN 源文件，池化与密集层为手写 C。

### 关键参数与调优

- 权重初始化一次、每轮只换输入：要做图案对照需保持 `init_weights` 在循环外，循环内只重绘 `img`。
- 四组抽取模数各不相同：改某一组模数只改变该组权重的范围，抽取顺序不变时其余组不受影响。
- `fill_rect` 的参数是 y 范围在前、x 范围在后：按 `(x0, x1, y0, y1)` 的习惯写调用会转置图案。
- `report` 先计时再打印：`latency_ms` 只覆盖 `run_inference` 与 argmax，不含打印。

### 预期输出与故障排查

预期输出：先打印一次 `f429-mnist start`，随后每轮打印 `pattern=5 predicted=N confidence=C latency_ms=M` 与 `pattern=blank predicted=N confidence=C latency_ms=M`，间隔约 1 秒。两种图案的预测每轮相同，复位后也相同，因为权重与输入都由固定种子与固定画法决定。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 两种图案预测随轮次漂移 | `init_weights` 被移入主循环，权重每轮重抽 | 把 `init_weights` 恢复到主循环之前只调用一次 |
| 数字 5 呈横置形状 | `fill_rect` 调用把 x 范围与 y 范围写反 | 按 `(y0, y1, x0, x1)` 的参数顺序复核五个矩形 |
| 改一组模数后全部预测漂移 | 抽取顺序被改动，后续组错位 | 对照 `init_weights` 的四组抽取顺序复核 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 73，`arm-none-eabi-size`：text 38464，data 9，bss 12188，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证权重只初始化一次的受控对照在真实 CMSIS-NN 卷积下的硬件行为。

## 深度文档（Round 74）

### 原理

本页讲通道末布局与输入偏移。卷积输出按通道末排列：元素下标为 `((y * CONV_OUT_W) + x) * CONV_CHANNELS + ch`，`conv_output` 与 `pooled` 共用同一布局。输入先做 `conv_input[i] = (int8_t)((int32_t)img[i] - 128)`，白色 255 变成 127、黑色 0 变成 -128，偏移不对称，`int8_t` 的 -128 与 127 正好是可表示两端。池化是 2×2 窗口、步长 2、无重叠：输出 `oy`/`ox` 读源窗口 `(2*oy, 2*ox)` 至 `(2*oy+1, 2*ox+1)`，`best` 先取左上角元素，再扫 `dy`/`dx` 的 4 个位置（含左上角本身一次重复比较）。卷积量化参数统一为 `multipliers[i] = 0x40000000`、`shifts[i] = 0`，`ctx.buf` 指向文件作用域的 `conv_scratch[32]`，`ctx.size` 由 `arm_convolve_s8_get_buffer_size` 现算。密集层用 `int32_t` 累加 `pooled[k] * dense_weights[o * DENSE_IN + k]`，`DENSE_IN` 为 `13 * 13 * 4 = 676`。`print_int` 对负数用 `-(value + 1)` 再加 1 的写法，避免 `INT32_MIN` 取负溢出。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | `GPIO_AF7_USART2`，推挽，高速，不上拉；本例只发送 |
| 器件 | STM32F429 | `STM32F429xx`，`startup_stm32f429xx.s`，链接脚本 `stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |
| 串口 | 调试输出 | 115200 8N1，无流控，`HAL_UART_Transmit` 阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。`img` 是 `main` 的栈上 `uint8_t[784]`，`scores` 是 `report` 的栈上 `int32_t[10]`；`conv_input`、`conv_output`、`pooled` 与权重均为文件作用域静态量。链接含 `arm_convolve_s8.c`、`arm_nn_mat_mult_kernel_s8_s16.c` 与 `arm_q7_to_q15_with_offset.c` 三个 CMSIS-NN 源文件。

### 关键参数与调优

- 通道末下标先乘 `CONV_CHANNELS` 再加 `ch`：改成通道首布局需同时改池化与密集层的索引。
- 输入偏移 -128 让黑白两端落在 -128 与 127：改偏移后激活钳位 `min = 0`、`max = 127` 的语义随之变化。
- 池化步长 2 无重叠：26×26 正好落成 13×13，改步长或窗口需同步 `POOL_W`/`POOL_H` 与 `DENSE_IN`。
- `conv_scratch` 固定 32 个 `int16_t`：`ctx.size` 变化时先确认它仍够用。

### 预期输出与故障排查

预期输出：先打印一次 `f429-mnist start`，随后每轮打印 `pattern=5 predicted=N confidence=C latency_ms=M` 与 `pattern=blank predicted=N confidence=C latency_ms=M`，间隔约 1 秒。`latency_ms` 只含 `run_inference`，argmax 在计时之后。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 池化结果整体偏移 | 通道末下标的乘法顺序被改 | 按 `((y * 26) + x) * 4 + ch` 复核池化索引 |
| 黑色像素被钳成与白色相同 | 输入偏移从 -128 改成 0 | 恢复 `img[i] - 128` 的偏移 |
| `print_int` 对最小值打印错误 | 负数分支改回直接取负 | 恢复 `-(value + 1) + 1U` 的写法 |
| 卷积输出错位 | `conv_scratch` 容量小于 `ctx.size` | 按 `arm_convolve_s8_get_buffer_size` 的返回值核对缓冲 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 74，`arm-none-eabi-size`：text 38464，data 9，bss 12188，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证通道末布局与 -128 输入偏移在真实 CMSIS-NN 卷积下的硬件行为。

## 深度文档（Round 75）

### 原理

本页讲定点量化范围与合成样本几何。`run_inference` 先把 8 位灰度图逐像素减 128 转成 `int8_t`，白 255 映射为 127，黑 0 映射为 -128，负值域比正值域多 1。卷积参数全部固定：输入偏移与输出偏移都是 0，步长 1，无填充，无膨胀，激活钳位为 [0, 127]，每通道乘子 `0x40000000`、移位 0。权重由 xorshift32 种子 `0x12345678U` 抽取，卷积核 `rng_next() % 17U - 8` 落在 [-8, 8]，卷积偏置 `rng_next() % 33U - 16` 落在 [-16, 16]，全连接权重 `rng_next() % 9U - 4` 落在 [-4, 4]，全连接偏置 `rng_next() % 65U - 32` 落在 [-32, 32]。合成数字 `5` 由 `fill_rect` 的五个包含端点矩形拼成：顶横 y 3–5、左竖 y 3–13、中横 y 12–14、右竖 y 13–23、底横 y 22–24，x 分别为 4–23、4–6、4–23、20–22、4–23；`make_blank` 只清零。卷积工作区 `conv_scratch` 是 32 个 `int16_t`，`ctx.size` 由 `arm_convolve_s8_get_buffer_size` 决定。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | `GPIO_AF7_USART2`，推挽，高速，不上拉；本例只发送 |
| 器件 | STM32F429 | `STM32F429xx`，`startup_stm32f429xx.s`，`stm32f429.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 2 MiB / `0x20000000` 256 KiB |
| 串口 | 调试输出 | 115200 8N1，无流控，`HAL_UART_Transmit` 阻塞发送 |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。`CMakeLists.txt` 额外链接 CMSIS-NN 的 `arm_convolve_s8.c`、`arm_nn_mat_mult_kernel_s8_s16.c` 与 `arm_q7_to_q15_with_offset.c`，工具链用 `-mfpu=fpv4-sp-d16 -mfloat-abi=softfp`。

### 关键参数与调优

- 输入偏移 -128 是非对称的：黑像素 -128 参与卷积求和，改偏移时同步检查激活钳位 [0, 127] 的上界。
- 乘子固定 `0x40000000`、移位 0：这是示例的固定缩放，换训练得到的量化参数时乘子与移位要成对更换。
- `fill_rect` 的 y/x 区间都包含端点：矩形高度是 `y1 - y0 + 1`，描边改粗时优先调 `y1`/`x1`，避免与相邻笔画重叠后形状改变。
- `conv_scratch` 大小与 `ctx.size` 绑定：换卷积尺寸后先查 `arm_convolve_s8_get_buffer_size` 的返回值再改数组长度。

### 预期输出与故障排查

预期输出：先打印一次 `f429-mnist start`，随后每轮打印 `pattern=5 predicted=N confidence=C latency_ms=M` 与 `pattern=blank` 的一行，间隔约 1 秒。`predicted` 是 0–9 的整数，`confidence` 是 top1 与 top2 的整数分数差。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 卷积输出全为 0 | 激活钳位下界被改或输入偏移错误 | 核对 `activation.min = 0` 与逐像素减 128 |
| 数字 5 的笔画缺失 | `fill_rect` 区间端点被改成不包含 | 按 y/x 区间复核五个矩形的端点 |
| 换尺寸后卷积崩溃 | `conv_scratch` 未按新 `ctx.size` 扩容 | 先算 `arm_convolve_s8_get_buffer_size` 再改数组 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 75，`arm-none-eabi-size`：text 38464，data 9，bss 12188，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证定点量化范围与合成数字几何在真实 CMSIS-NN 卷积下的硬件行为。

## 深度文档（Round 76）

### 原理

本页讲池化几何、末层累加范围与计时口径。卷积步长 1、无填充，28×28 输入经 3×3 卷积恰好得到 26×26 输出（28 − 3 + 1），无余数。池化是互不重叠的 2×2 最大值池化：`conv_output` 与 `pooled` 都是通道最内层布局，索引分别为 `((2*oy + dy) * CONV_OUT_W + 2*ox + dx) * CONV_CHANNELS + ch` 与 `(oy * POOL_W + ox) * CONV_CHANNELS + ch`，26 恰好被 2 整除，13×13 池化输出无丢弃行列。每个池化格取 2×2 四个值中的最大值，激活钳位下界 0 保证池化值非负。末层是纯整数累加：`DENSE_IN` 为 13 × 13 × 4 = 676，`pooled` 最大 127、权重范围 [-4, 4]，最坏 `|acc|` 约 676 × 127 × 4 = 343648 加偏置 32，远在 `int32_t` 内。`report` 的 `latency_ms` 只量 `run_inference`，`make_digit_five`/`make_blank` 在主循环里先于 `report` 调用，不计入。`print_int` 对负数用 `-(value + 1) + 1U` 取绝对值，`INT32_MIN` 也能正确打印。`img` 是 784 字节栈数组，`conv_input`、`conv_output`、`pooled`、权重与 `conv_scratch`（32 个 `int16_t`）都是文件作用域静态量。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | `GPIO_AF7_USART2`，推挽，高速，不上拉；本例只发送 |
| 器件 | STM32F429 | `STM32F429xx`，`startup_stm32f429xx.s`，`stm32f429.ld`（FLASH 2 MiB / RAM 256 KiB，栈 0x400） |
| 串口 | 调试输出 | 115200 8N1，无流控，`HAL_UART_Transmit` 阻塞发送，`HAL_MAX_DELAY` |

`HAL_MspInit` 只使能 GPIOA 时钟，`HAL_UART_MspInit` 使能 USART2 时钟并配置 PA2/PA3。`CMakeLists.txt` 额外链接 CMSIS-NN 的 `arm_convolve_s8.c`、`arm_nn_mat_mult_kernel_s8_s16.c` 与 `arm_q7_to_q15_with_offset.c`，并引入 `CMSIS/NN/Include` 与 `CMSIS/DSP/Include`。工具链 `-mfpu=fpv4-sp-d16 -mfloat-abi=softfp`，本例推理本身是定点整数运算，FPU 不参与卷积。

### 关键参数与调优

- `IMG_W`/`IMG_H` 28、`CONV_OUT_*` 26、`POOL_*` 13 是联动尺寸：改输入尺寸时卷积输出为输入减 2，池化尺寸取卷积输出的一半，`DENSE_IN` 由宏自动重算，`dense_weights` 数组随之变化。
- 池化取最大值而非平均：笔画边缘的亮点会被保留，改成平均池化会整体拉低分数，`confidence` 的量级随之改变。
- `conv_scratch` 固定 32 个 `int16_t`：换卷积尺寸或通道数后先查 `arm_convolve_s8_get_buffer_size` 的返回值再定长度，`ctx.size` 只是运行时赋值。
- `latency_ms` 不含图像合成：比较卷积优化时以它为准，比较整轮节拍时还要加上 `make_*` 与打印时间。
- 权重范围由 xorshift 抽取决定（卷积核 [-8, 8]、全连接 [-4, 4]）：换成训练权重时同步检查激活钳位与末层累加范围。

### 预期输出与故障排查

预期输出：先打印一次 `f429-mnist start`，随后每轮打印 `pattern=5 predicted=N confidence=C latency_ms=M` 与 `pattern=blank` 的一行，间隔约 1 秒。`predicted` 是 0–9 的整数，`confidence` 是 top1 与 top2 的整数分数差，`blank` 样本的分数由全 -128 输入决定。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 池化后分数整体偏低 | 池化误用平均或通道索引错位 | 按通道最内层索引复核 `pooled` 的写入顺序 |
| 换尺寸后输出行列错位 | `CONV_OUT_*` 未随输入尺寸减 2 | 先按输入减 2 重算卷积输出与池化尺寸 |
| 预测在两次上电间变化 | `init_weights` 抽取顺序被改动 | 恢复 `0x12345678U` 种子与四组抽取的原顺序 |
| `latency_ms` 与主观节拍不符 | 计时不含图像合成与打印 | 以 `report` 内计时口径解读，整轮节拍另算 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 76，`arm-none-eabi-size`：text 38464，data 9，bss 12188，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 2×2 最大值池化与末层整数累加在真实 CMSIS-NN 卷积下的硬件行为。
