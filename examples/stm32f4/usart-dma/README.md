# usart-dma — STM32F407 USART1 DMA transmit/receive

## 目的

Send a banner and capture a 16-byte receive buffer over
USART1 using DMA (TX DMA2 Stream7, RX DMA2 Stream5), then
report the first two received bytes. No external hardware
is needed — the on-board UART suffices.

## 原理

PA9/PA10 are `GPIO_AF7_USART1` at 115200 8N1. `HAL_UART_MspInit`
initializes DMA2 Stream7 (channel 4, memory-to-peripheral) as
`uart->hdmatx` and DMA2 Stream5 (channel 4, peripheral-to-memory)
as `uart->hdmarx`. `HAL_UART_Transmit_DMA` sends the banner;
`HAL_UART_TxCpltCallback` sets `tx_done`. `HAL_UART_Receive_DMA`
arms a 16-byte buffer; `HAL_UART_RxCpltCallback` sets
`rx_done`, and the first two bytes are printed as hex. DMA
interrupts route through `DMA2_Stream7_IRQHandler` and
`DMA2_Stream5_IRQHandler` into `HAL_DMA_IRQHandler`. Independent
rewrite; no reference implementation was copied.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX | PA9 | DMA2 Stream7, channel 4 |
| USART1 RX | PA10 | DMA2 Stream5, channel 4 |

## 预期行为

After flashing, UART prints `usart-dma ready`, then `rx arm`.
Send 16 bytes on the same port; the firmware then prints
`rx[0]=0x`, `rx[1]=0x` and `usart-dma done`.

## 构建

```sh
cmake -S examples/stm32f4/usart-dma -B build/usart-dma \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/usart-dma
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
sending 16 bytes on USART1 (PA9/PA10, 115200 8N1) and observing
the `rx[0]`/`rx[1]` report.

## 状态

Build VERIFIED (Round 35). Hardware INCONCLUSIVE — on-board UART
availability was not confirmed and flashing was not run.

## 深度文档（Round 47）

### 原理

`usart-dma` 用 USART1 的 DMA 收发做一次性演示：先用
`HAL_UART_Transmit_DMA` 发送 banner，`DMA2_Stream7_IRQHandler`
把完成事件交给 `HAL_DMA_IRQHandler(uart_handle.hdmatx)`，
`HAL_UART_TxCpltCallback` 置 `tx_done`；主循环轮询等待后
用 `HAL_UART_Receive_DMA` 武装 16 字节接收，`DMA2_Stream5_IRQHandler`
经 `uart_handle.hdmarx` 完成，`HAL_UART_RxCpltCallback` 置
`rx_done`，随后打印 `rx[0]` 与 `rx[1]`。数据搬运由 DMA 完成，
CPU 只等待完成标志；与 `uart-echo-it` 的中断收发相比，
批量传输时 CPU 占用显著更低。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART1 TX | PA9 (`GPIO_AF7_USART1`) | `GPIO_MODE_AF_PP` |
| USART1 RX | PA10 (`GPIO_AF7_USART1`) | 同上 |
| 器件 | USB-UART / ST-LINK VCP | 115200 8N1 |

DMA 参数（`stm32f4xx_hal_msp.c`）：TX = DMA2 Stream7、通道 4
（内存→外设）；RX = DMA2 Stream5、通道 4（外设→内存）；
`DMA2_Stream7_IRQn` / `DMA2_Stream5_IRQn` 均优先级 2。

### 关键参数与调优

- DMA 流/通道映射固定：USART1 TX = DMA2 Stream7 ch4、
  RX = DMA2 Stream5 ch4（RM0090）。换 USART 外设时必须
  按参考手册重配 `stm32f4xx_hal_msp.c`，`HAL_UART_*_DMA`
  不会自动选择流。
- 接收长度 16 字节：`HAL_UART_Receive_DMA` 收到满 16 字节
  才触发完成回调；发送少于 16 字节的终端输入会一直等待。
  需要不定长输入时应改用空闲中断或 DMA 循环模式。
- 完成标志 `tx_done` / `rx_done` 是 `volatile uint8_t`：
  静态初值 0 适合本例的一次性流程；复用时发起传输前必须
  清零，否则等待循环立即退出。
- 等待粒度 10 ms：banner 发送约 1 ms，等待循环的开销远大于
  传输本身；实时性要求高时在回调里直接处理结果。
- 本例只打印 `rx[0]` 与 `rx[1]`：验证 DMA 接收路径是否
  打通；扩展时打印全部 16 字节。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端发送满 16
字节后打印 `rx[0]=0x..`、`rx[1]=0x..` 与 `usart-dma done`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 无 banner | DMA TX 中断未触发 | 检查 DMA2 Stream7 IRQ 与 `hdmatx` |
| 卡在 `rx arm` | 接收未满 16 字节 | 发送满 16 字节再观察 |
| `rx[0]=0x00` | RX 引脚接错 | 检查 PA10 接线 |
| 无任何输出 | DMA 流/通道映射错误 | 核对 `stm32f4xx_hal_msp.c` 的 Stream7/Stream5 |
| 接收到的数据错位 | 波特率不一致 | 核对 115200 8N1 |

硬件行为 INCONCLUSIVE：未烧录、未在真实终端上验证 DMA 收发。

## 深度文档（Round 48）

### 原理

本页对比 DMA 与中断两种收发模型的完成判定：`HAL_UART_Transmit_DMA`
与 `HAL_UART_Receive_DMA` 启动 DMA 流后立即返回，数据搬运由
DMA 引擎完成，`DMA2_Stream7_IRQHandler` / `DMA2_Stream5_IRQHandler`
经 `HAL_DMA_IRQHandler` 把完成事件送回 HAL，`HAL_UART_TxCpltCallback`
/ `HAL_UART_RxCpltCallback` 置 `tx_done` / `rx_done`。DMA 模式的
完成标志是“整个缓冲搬完”，而中断模式（`uart-echo-it`）的完成
标志是“单个字节收/发完”——前者适合批量传输，后者适合逐字节
交互。`uart_handle.hdmatx` 与 `uart_handle.hdmarx` 是 MSP 在
`HAL_UART_MspInit` 里绑定的 DMA 句柄，`HAL_UART_*_DMA` 内部
按此句柄选择流，应用层无需关心 Stream 编号。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART1 TX | PA9 (`GPIO_AF7_USART1`) | DMA2 Stream7 ch4 内存→外设 |
| USART1 RX | PA10 (`GPIO_AF7_USART1`) | DMA2 Stream5 ch4 外设→内存 |
| 器件 | USB-UART / ST-LINK VCP | 115200 8N1 |

DMA 配置（`stm32f4xx_hal_msp.c`）：内存自增、外设地址固定、
`DMA2_Stream7_IRQn` / `DMA2_Stream5_IRQn` 均优先级 2。

### 关键参数与调优

- `hdmatx` / `hdmarx` 的绑定时机：DMA 句柄在 `HAL_UART_Init`
  触发的 `HAL_UART_MspInit` 里初始化，`main` 里直接调用
  `HAL_UART_Transmit_DMA` 时句柄已就绪；若在 `HAL_UART_Init`
  之前调用 DMA 传输，句柄为空会失败。
- 16 字节固定长度的等待语义：`HAL_UART_Receive_DMA` 收到
  满 16 字节才置 `rx_done`，终端发送不足 16 字节时
  `while (!rx_done)` 永久等待；需要不定长输入时应改用
  空闲线中断（`HAL_UARTEx_ReceiveToIdle_DMA`）或循环 DMA。
- `tx_done` / `rx_done` 的清零责任：本例各用一次，静态初值
  0 足够；循环收发时必须在每次 `HAL_UART_*_DMA` 之前清零
  对应标志，否则等待循环立即退出。
- DMA 与中断的优先级：DMA 流中断与 USART 中断共用优先级
  2；若 DMA 完成回调里做耗时处理，会延迟下一个字节的
  中断接收，批量场景应保持回调轻量。
- 本例不重写 `HAL_UART_ErrorCallback`：DMA 错误（如传输
  溢出）时 `rx_done` / `tx_done` 保持 0，主循环靠等待
  超时退出——本例无超时，错误时永久等待。生产实现应
  在错误回调里置位标志并上报。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端发送满 16
字节后打印 `rx[0]=0x..`、`rx[1]=0x..` 与 `usart-dma done`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 永久等待 `rx arm` | 接收未满 16 字节 | 发送满 16 字节再观察 |
| DMA 传输失败 | `hdmatx`/`hdmarx` 未绑定 | 确认 `HAL_UART_Init` 先于 DMA 调用 |
| 错误时卡死 | 无错误回调兜底 | 重写 `HAL_UART_ErrorCallback` 置位标志 |
| 等待立即退出 | 完成标志未清零 | 每次传输前清零 `tx_done` / `rx_done` |
| 数据错位 | 波特率不一致 | 核对 115200 8N1 |

硬件行为 INCONCLUSIVE：未烧录、未在真实终端上验证 DMA 收发。

## 深度文档（Round 49）

### 原理

本页分析 DMA 收发的资源占用与失败模式：`HAL_UART_Transmit_DMA`
与 `HAL_UART_Receive_DMA` 启动 DMA 流后立即返回，CPU 只在
`while (!tx_done)` / `while (!rx_done)` 里以 10 ms 粒度轮询。
DMA 模式下 CPU 不参与逐字节搬运，但本例的等待循环仍是
忙等——`HAL_Delay(10)` 只是降低 CPU 占用，没有真正让出
控制权。`uart_write` 用的阻塞 `HAL_UART_Transmit` 与 DMA
传输共用同一个 UART：banner 用 DMA 发完后，主循环才用
阻塞方式打印 `rx arm`，两者时序上串行，不会冲突；若在
DMA 传输未完成时调用阻塞发送，会与 DMA 抢占 TX 通道。
`HAL_UART_ErrorCallback` 未重写，DMA 错误时 `tx_done` /
`rx_done` 保持 0，主循环永久等待。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART1 TX | PA9 (`GPIO_AF7_USART1`) | DMA2 Stream7 ch4 内存→外设 |
| USART1 RX | PA10 (`GPIO_AF7_USART1`) | DMA2 Stream5 ch4 外设→内存 |
| 器件 | USB-UART / ST-LINK VCP | 115200 8N1 |

DMA 配置（`stm32f4xx_hal_msp.c`）：内存自增、外设地址固定、
`DMA2_Stream7_IRQn` / `DMA2_Stream5_IRQn` 均优先级 2。

### 关键参数与调优

- 阻塞发送与 DMA 传输的互斥：`uart_write` 在 DMA 传输
  完成后才调用；若在 `tx_done` 未置位时调用阻塞发送，
  会与 DMA 抢占 TX 通道导致数据错乱。批量场景应统一
  用 DMA 或统一用中断发送。
- 等待循环的 `HAL_Delay(10)`：banner 发送约 1 ms，
  10 ms 粒度意味着实际等待 10–20 ms；实时性要求高时
  在回调里直接处理结果，避免轮询延迟。
- 16 字节固定长度的等待语义：`HAL_UART_Receive_DMA`
  收到满 16 字节才置 `rx_done`，终端发送不足 16 字节
  时永久等待；需要不定长输入时应改用空闲线中断
  （`HAL_UARTEx_ReceiveToIdle_DMA`）。
- `tx_done` / `rx_done` 的清零责任：本例各用一次，
  静态初值 0 足够；循环收发时必须在每次 `HAL_UART_*_DMA`
  之前清零对应标志，否则等待循环立即退出。
- `HAL_UART_ErrorCallback` 缺失：DMA 错误时无兜底，
  主循环永久等待。重写错误回调置位标志并打印错误
  码是快速失败的最小改动。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端发送满 16
字节后打印 `rx[0]=0x..`、`rx[1]=0x..` 与 `usart-dma done`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 永久等待 `rx arm` | 接收未满 16 字节 | 发送满 16 字节再观察 |
| 数据错乱 | 阻塞发送与 DMA 抢占 | 等 `tx_done` 后再阻塞发送 |
| 错误时卡死 | 无错误回调兜底 | 重写 `HAL_UART_ErrorCallback` 置位标志 |
| 等待立即退出 | 完成标志未清零 | 每次传输前清零 `tx_done` / `rx_done` |
| DMA 传输失败 | `hdmatx`/`hdmarx` 未绑定 | 确认 `HAL_UART_Init` 先于 DMA 调用 |

硬件行为 INCONCLUSIVE：未烧录、未在真实终端上验证 DMA 收发。

## 深度文档（Round 50）

本页复盘 DMA 句柄的绑定生命周期：`hdmatx` 与
`hdmarx` 不是在 `main` 里设置的，而是在
`HAL_UART_Init` 触发的 MSP 初始化里绑定的。

### 原理

`uart_init` 先把 PA9、PA10 配为 `GPIO_AF7_USART1`，
再调用 `HAL_UART_Init`。后者内部调用
`HAL_UART_MspInit`，在 USART1 分支里初始化两个
静态 DMA 句柄：`dma_tx` 绑定 DMA2 Stream7、通道 4、
内存到外设，`dma_rx` 绑定 DMA2 Stream5、通道 4、
外设到内存，两者均为 `DMA_NORMAL`、字节对齐、
`MemInc` 使能。完成后 `uart->hdmatx = &dma_tx`、
`uart->hdmarx = &dma_rx`，并使能两个流的中断。
句柄声明在 `stm32f4xx_hal_msp.c` 的静态存储区，
`HAL_UART_Init` 返回后指针依然有效。

`main` 调用 `HAL_UART_Transmit_DMA` 发送 banner，
经 `uart_handle.hdmatx` 完成，`HAL_UART_TxCpltCallback`
置 `tx_done`；接收侧经 `uart_handle.hdmarx` 完成，
置 `rx_done`。在 `HAL_UART_Init` 之前调用任何
`HAL_UART_*_DMA` 时，`hdmatx` 与 `hdmarx` 仍是
未赋值的空指针。`rx_buffer` 是文件作用域的
`static uint8_t rx_buffer[16]`，不依赖 `main` 栈帧。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，115200 8N1 |
| DMA2 Stream7 / 5 | USART1 TX / RX | 通道 4，内存到外设 / 外设到内存 |
| 器件 | 终端 / 串口工具 | 发送满 16 字节触发接收完成 |

### 关键参数与调优

- 初始化顺序是硬约束：`HAL_UART_Init` 必须先于
  第一次 DMA 调用，否则 `hdmatx` 为空，中断
  处理也会对空句柄调用 `HAL_DMA_IRQHandler`。
- 接收长度固定为 `sizeof(rx_buffer)`，即 16 字节，
  收到满 16 字节才置 `rx_done`。不定长输入
  需要改用空闲线接收。
- `DMA_NORMAL` 每次传输后流即停止。重复收发时
  每次都要重新调用 DMA 接口，并先清零对应的
  `tx_done` / `rx_done`。`sizeof(banner) - 1U`
  只适用于以 `'\0'` 结尾的字符串常量。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端
发送满 16 字节后打印 `rx[0]=0x..`、`rx[1]=0x..`
与 `usart-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| DMA 调用立即返回错误 | `HAL_UART_Init` 尚未执行 | 把 DMA 调用移到 `uart_init` 之后 |
| banner 多出一个空字节 | 长度误用 `sizeof(banner)` | 使用 `sizeof(banner) - 1U` |
| 接收不到完成 | 发送不足 16 字节 | 发送满 `sizeof(rx_buffer)` 字节 |
| 中断处理崩溃 | `hdmatx` / `hdmarx` 未绑定 | 确认 MSP 里已执行 `HAL_DMA_Init` 并赋值 |
| 第二次收发无响应 | `DMA_NORMAL` 未重新武装 | 每次传输前清零标志并重新调用 DMA 接口 |

硬件行为 INCONCLUSIVE：未烧录、未在真实终端上验证 DMA 句柄绑定与 16 字节接收。

## 深度文档（Round 51）

本页对比 DMA、阻塞与中断三种收发模型在本例的适用边界：16 字节批量用 DMA，日志用阻塞，流式接收用中断逐字节。

### 原理

本例同时用了两种收发模型。DMA 路径：`HAL_UART_Transmit_DMA`
发送 `banner` 经 DMA2 Stream7（通道 4，内存到外设），
`HAL_UART_TxCpltCallback` 置 `tx_done`；`HAL_UART_Receive_DMA`
接收 16 字节经 DMA2 Stream5（通道 4，外设到内存），
`HAL_UART_RxCpltCallback` 置 `rx_done`。两个 DMA 处理函数
分别调用 `HAL_DMA_IRQHandler(uart_handle.hdmatx)` 与
`HAL_DMA_IRQHandler(uart_handle.hdmarx)`。阻塞路径里
`uart_write` 与 `print_hex` 用 `HAL_UART_Transmit(..., HAL_MAX_DELAY)`
发日志，CPU 在发送期间完全占用；`main` 先等 `tx_done` 再打印
`rx arm`，靠完成标志做屏障，避免两路抢占同一串口。

中断逐字节模型在本文件里没有出现：没有 `HAL_UART_Receive_IT`，
也没有 `USART1_IRQHandler`。该模型每收到一字节回调一次，
处理一字节并重新武装接收，适合不定长流式输入，
代价是每字节一次中断与一次重武装。三种模型的取舍如下：

| 模型 | 本例用途 | 优势 | 代价 |
| --- | --- | --- | --- |
| DMA | `banner` 发送与 16 字节接收 | 批量搬运后一次完成回调 | 固定长度，需句柄绑定与完成标志 |
| 阻塞 | `uart_write` / `print_hex` 日志 | 无中断配置，最简单 | 发送期间 CPU 被占用 |
| 中断逐字节 | 本例未用 | 流式与不定长，字节级处理 | 每字节回调加重武装，状态机更复杂 |

等待粒度决定了观察到的延迟。`while (!tx_done)` 与
`while (!rx_done)` 每次 `HAL_Delay(10)`，粒度为 10 ms。
`banner` 为 `"usart-dma ready\n"`，`sizeof(banner) - 1U`
去掉结尾 `\0` 后长度为 17 字节；115200 8N1 下每字节
约 86.8 µs，17 字节约 1.48 ms，16 字节接收约 1.39 ms。
两次等待都小于一个轮询粒度，程序看到的是 10 ms 量化
延迟而非传输时间。`tx_done` 与 `rx_done` 为 `volatile uint8_t`，
只置位一次，`main` 只做一轮收发。`rx_buffer` 是文件作用域
的 `static uint8_t rx_buffer[16]`，接收长度固定为
`sizeof(rx_buffer)`，不足 16 字节时 `rx_done` 不置位。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，115200 8N1 |
| DMA2 Stream7 | USART1 TX | 通道 4，内存到外设 |
| DMA2 Stream5 | USART1 RX | 通道 4，外设到内存 |
| 器件 | 终端 / 串口工具 | 发送满 16 字节触发接收完成 |

### 关键参数与调优

- DMA 适合固定长度批量：16 字节接收一次完成，CPU 只轮询标志。需要不定长输入时改用中断逐字节或空闲线接收，DMA 的固定长度反而是约束。
- `HAL_Delay(10)` 轮询粒度远大于 1.4 ms 的实际传输。改成忙等或中断唤醒可消除量化延迟，但当前单轮演示不需要。
- `sizeof(banner) - 1U` 只适用于以 `\0` 结尾的字符串常量。发送二进制数据时长度必须按实际字节数给出。
- 两个 DMA 流均为 `DMA_NORMAL`、字节对齐、`MemInc` 使能。重复收发时每次都要先清零 `tx_done` / `rx_done` 再重新调用 DMA 接口。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端发送满 16 字节后打印 `rx[0]=0x..`、`rx[1]=0x..` 与 `usart-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 发送 15 字节后无 `rx[0]` | 接收长度固定为 16 字节 | 发送满 `sizeof(rx_buffer)` 字节 |
| `banner` 多出一个空字节 | 长度误用 `sizeof(banner)` | 使用 `sizeof(banner) - 1U` |
| 等待时间与传输时间不符 | `HAL_Delay(10)` 量化大于实际 1.4 ms | 按轮询粒度理解延迟，或改用中断唤醒 |
| 阻塞打印与 DMA 发送冲突 | 未等 `tx_done` 就调用 `uart_write` | 保持完成标志屏障后再打印 |
| 接收错误后永久等待 | 没有 `HAL_UART_ErrorCallback` 兜底 | 增加错误回调置位 `rx_done` |

硬件行为 INCONCLUSIVE：未烧录、未在真实终端上验证 DMA 与阻塞的屏障时序及 10 ms 轮询量化。

## 深度文档（Round 52）

### 原理

本页讲等待循环的轮询代价与回调设计。`main` 先
`HAL_UART_Transmit_DMA` 发送 `"usart-dma ready\n"`
（17 字节），再 `while (!tx_done) { HAL_Delay(10); }`。
`HAL_Delay` 是 SysTick 忙等，CPU 在 10 ms 量化
粒度内持续占用而非睡眠。115200 8N1 下 17 字节
约 1.48 ms，传输远快于一个轮询周期，主循环看到
的延迟是 10 ms 量化而非实际传输时间。发送完成后
才打印 `rx arm` 并武装接收，靠 `tx_done` 做屏障，
避免阻塞 `uart_write` 与 DMA 发送抢同一串口。

`tx_done` 与 `rx_done` 是 `volatile uint8_t` 标志，
只在 `HAL_UART_TxCpltCallback` 与
`HAL_UART_RxCpltCallback` 中由中断置 1。主循环
不清除标志，本例只做一轮收发。`rx_done` 只在
`HAL_UART_Receive_DMA(..., sizeof(rx_buffer))` 的
16 字节全部到达后置位，少于 16 字节时主循环
继续等待。DMA 流中断 `DMA2_Stream7_IRQHandler`
与 `DMA2_Stream5_IRQHandler` 只转发给
`HAL_DMA_IRQHandler(uart_handle.hdmatx / hdmarx)`，
完成回调才置标志，回调本身不处理数据。

改用 `HAL_UARTEx_ReceiveToIdle_DMA` 后，接收在
空闲线检测到帧结束时以实际字节数回调
`HAL_UARTEx_RxEventCallback`，`rx_done` 可在不满
16 字节时置位。此时必须记录回调传入的 `Size`，
并决定接受部分帧还是只在 `Size == 16` 时打印；
否则 `rx_buffer` 尾部残留上一轮数据。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，115200 8N1 |
| DMA2 Stream7 | USART1 TX | 通道 4，内存到外设 |
| DMA2 Stream5 | USART1 RX | 通道 4，外设到内存 |
| 器件 | 终端 / 串口工具 | 发送满 16 字节触发接收完成 |

### 关键参数与调优

- `HAL_Delay(10)` 轮询粒度大于 1.5 ms 传输。改
  为事件唤醒可消除量化延迟，但当前单轮演示
  无需额外同步原语。
- 两个标志只置位不清零。复用收发时每次调用
  DMA 接口前先清零对应标志，否则 `while` 立即
  退出并读到旧数据。
- `rx_done` 绑定固定长度 16 字节。需要不定长
  输入时改用空闲线接收，并按回调 `Size` 判定。
- 回调只检查 `uart->Instance == USART1`。多串
  口共用回调时实例判断缺失会串扰标志。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端
发送满 16 字节后打印 `rx[0]=0x..`、`rx[1]=0x..`
与 `usart-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 发送 15 字节后永久等待 | `rx_done` 只在满 16 字节后置位 | 发送满 `sizeof(rx_buffer)` 字节 |
| 等待时间约 10 ms 而非 1.5 ms | `HAL_Delay(10)` 量化大于传输时间 | 按轮询粒度理解延迟，或改用中断唤醒 |
| 第二轮立即打印旧数据 | `tx_done` / `rx_done` 未在复用前清零 | 每次 DMA 调用前清零对应标志 |
| 改空闲线接收后尾部数据异常 | 未记录回调 `Size`，残留旧 `rx_buffer` | 按 `Size` 限定有效字节范围 |

硬件行为 INCONCLUSIVE：未烧录、未在真实终端上验证 10 ms 忙等轮询代价、完成标志复用与空闲线接收的字节数判定。

## 深度文档（Round 53）

### 原理

本页讲 DMA 请求映射与流的选择。STM32F407
上 USART1 的发送与接收 DMA 请求都路由到
DMA2：发送用 DMA2 Stream7 通道 4，接收用
DMA2 Stream5 通道 4，见 RM0090 的 DMA
请求映射表。DMA1 服务的是 USART2、USART3
等外设，本例 `HAL_MspInit` 只使能
`__HAL_RCC_DMA2_CLK_ENABLE`，因此
`HAL_UART_MspInit` 在 USART1 分支里把
`dma_tx` 绑到 Stream7、`dma_rx` 绑到
Stream5，方向分别为内存到外设与外设到内存，
并通过 `uart->hdmatx` 与 `uart->hdmarx`
交给 HAL。`DMA2_Stream7_IRQHandler` 转发
`uart_handle.hdmatx`，`DMA2_Stream5_IRQHandler`
转发 `uart_handle.hdmarx`，中断与句柄的配对
由流号决定。

两路流均为 `DMA_NORMAL`。发送侧
`HAL_UART_Transmit_DMA` 发完 17 字节横幅后
停在 `NDTR` 归零，`HAL_UART_TxCpltCallback`
置 `tx_done`。接收侧 `HAL_UART_Receive_DMA`
以 `sizeof(rx_buffer)` 即 16 字节为一轮，
`rx_done` 只在满 16 字节后置位；`DMA_NORMAL`
下流不会回卷到缓冲开头。若接收改用循环
模式，流会在 `rx_buffer` 内往复写入，
`rx_done` 的完成语义不再成立，需要半满与
全满回调配合才能消费数据。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，115200 8N1 |
| DMA2 Stream7 | USART1 TX | 通道 4，内存到外设，`DMA_NORMAL` |
| DMA2 Stream5 | USART1 RX | 通道 4，外设到内存，`DMA_NORMAL` |
| 器件 | 终端 / 串口工具 | 接收满 16 字节才触发完成 |

### 关键参数与调优

- USART1 必须用 DMA2。把 `dma_tx` 与
  `dma_rx` 换到 DMA1 的流上时，USART1 的
  DMA 请求到不了该流，`tx_done` 与
  `rx_done` 都不会置位。
- `hdmatx` 与 `hdmarx` 的绑定在
  `HAL_UART_MspInit` 内完成。中断处理函数
  按流号转发句柄，句柄绑定错位时回调
  收到的是错误方向的完成事件。
- 接收 `DMA_NORMAL` 是一次性 16 字节。
  连续接收场景改循环模式前，先补半满 /
  全满回调与双缓冲消费逻辑。
- 两路流均为字节对齐、`MemInc` 使能、
  `PeriphInc` 禁用、`DMA_PRIORITY_HIGH`。
  换缓冲区长度时只改 `HAL_UART_Receive_DMA`
  的长度参数，流配置无需重设。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；
终端发送满 16 字节后打印 `rx[0]=0x..`、
`rx[1]=0x..` 与 `usart-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 发送横幅后永久等待 | USART1 请求未路由到所选流，`tx_done` 未置位 | 确认发送用 DMA2 Stream7 通道 4 |
| 接收满 16 字节仍不打印 | `hdmarx` 未绑定 Stream5，或中断转发错句柄 | 检查 `HAL_UART_MspInit` 的 `uart->hdmarx` 绑定 |
| 发收方向颠倒 | Stream7 与 Stream5 的方向配置互换 | 发送为内存到外设，接收为外设到内存 |
| 循环接收后数据覆盖 | `DMA_NORMAL` 改循环后无半满回调消费 | 补半满 / 全满回调，或保持 `DMA_NORMAL` |

硬件行为 INCONCLUSIVE：未烧录、未验证 USART1 DMA 请求映射到 DMA2 Stream7 / Stream5、流互换与循环接收模式的硬件行为。

## 深度文档（Round 54）

### 原理

本页讲横幅长度与静态存储。`main` 内的
`static const char banner[] = "usart-dma ready\n";`
含 16 个可见字符加换行，`sizeof(banner)` 为 17，
含末尾的 NUL。`HAL_UART_Transmit_DMA` 的长度
参数取 `(uint16_t)(sizeof(banner) - 1U)`，即 16，
只发送字符与换行，NUL 不上总线。长度参数的
单位是字节，`sizeof` 减 1 的写法把终止符从
发送范围排除，换横幅文本时长度自动跟随。

`static` 使 `banner` 的生命周期覆盖整个
`main`，存储在只读区，地址在 DMA 异步搬运
期间保持稳定。`HAL_UART_Transmit_DMA` 立即
返回，DMA 随后从该地址读数据；若用自动数组，
地址只在当前栈帧内有效，函数返回后指针失效。
本例 `main` 永不返回，`static` 的作用是把
这一前提写进声明。发送时把 `banner` 转成
`(uint8_t *)`，去掉 `const` 只是满足 HAL 签名，
DMA 只读不写该缓冲。

`rx_buffer` 是文件作用域的 `static uint8_t
rx_buffer[16]`，零初始化，地址同样稳定。
`HAL_UART_Receive_DMA` 以 `sizeof(rx_buffer)`
即 16 字节武装接收。`tx_done` 与 `rx_done` 是
文件作用域的 `volatile uint8_t`，由
`HAL_UART_TxCpltCallback` 与
`HAL_UART_RxCpltCallback` 在 USART1 完成时置 1。
主循环用 `while (!tx_done)` 与 `while (!rx_done)`
配合 `HAL_Delay(10)` 等待，两标志从不复位，
只支撑一次发送与一次接收。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，115200 8N1 |
| DMA2 Stream7 | USART1 TX | 通道 4，内存到外设，`DMA_NORMAL` |
| DMA2 Stream5 | USART1 RX | 通道 4，外设到内存，`DMA_NORMAL` |
| 存储 | `banner` / `rx_buffer` | `static`，16 字节，地址稳定 |

### 关键参数与调优

- 长度取 `sizeof(banner) - 1U`，不要改成
  `strlen(banner)` 以外的硬编码数。硬编码 16
  在横幅改动后会多发 NUL 或截断最后一个字符。
- `banner` 去掉 `static` 后，当前 `main` 不返回
  时仍可工作，但把发送逻辑移进子函数后栈帧
  消失，DMA 会读到失效地址。静态声明应随
  发送逻辑一起保留。
- `tx_done` 与 `rx_done` 只置位不复位。复用
  每次发送前须清 0，否则第二次等待立即通过，
  打印尚未搬完的数据。
- 等待循环每 10 ms 轮询一次。完成标志置位后
  最多再等一个 `HAL_Delay(10)` 才被主循环
  观察到，时序敏感的后续操作应以回调为准。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；
终端发送满 16 字节后打印 `rx[0]=0x..`、
`rx[1]=0x..` 与 `usart-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 横幅末尾多出一个空字符 | 长度误用 `sizeof(banner)`，NUL 被一同发送 | 长度改回 `sizeof(banner) - 1U` |
| 第二次发送立即打印旧数据 | `tx_done` 未在发送前清 0 | 每次 `HAL_UART_Transmit_DMA` 前复位标志 |
| 接收数据随机或全 0 | `rx_buffer` 改为局部变量，DMA 读到失效栈地址 | 保持文件作用域 `static` 声明 |
| 永久等待 `rx_done` | 终端发送不足 16 字节，`DMA_NORMAL` 未搬满 | 补满 16 字节，或改接收长度与等待条件 |

硬件行为 INCONCLUSIVE：未烧录、未验证 `sizeof(banner) - 1U` 长度排除 NUL、静态缓冲地址在 DMA 异步搬运期间稳定的硬件行为。

## 深度文档（Round 55）

### 原理

本页讲 DMA 中断处理函数的路由。`HAL_UART_MspInit`
的 `USART1` 分支把 `dma_tx` 配为 `DMA2_Stream7`、
通道 4、`DMA_MEMORY_TO_PERIPH`，挂到
`uart->hdmatx` 并以优先级 2 使能
`DMA2_Stream7_IRQn`；`dma_rx` 配为
`DMA2_Stream5`、通道 4、`DMA_PERIPH_TO_MEMORY`，
挂到 `uart->hdmarx` 并使能 `DMA2_Stream5_IRQn`。
`DMA2_Stream7_IRQHandler` 调用
`HAL_DMA_IRQHandler(uart_handle.hdmatx)`，
`DMA2_Stream5_IRQHandler` 调用
`HAL_DMA_IRQHandler(uart_handle.hdmarx)`。
`HAL_DMA_IRQHandler` 按句柄的 `Instance` 定位流，
清除标志，再触发串口完成回调。

完成回调是全局入口。`HAL_UART_TxCpltCallback`
与 `HAL_UART_RxCpltCallback` 都以
`uart->Instance == USART1` 为守卫，满足时才
分别置 `tx_done = 1U` 与 `rx_done = 1U`。`main`
先发横幅并轮询 `tx_done`，再武装 16 字节接收
并轮询 `rx_done`。若处理函数把句柄调错，
`DMA2_Stream7` 的完成中断会以 `hdmarx` 的
身份清除 `DMA2_Stream5` 的标志，发送完成
回调不被触发，`tx_done` 始终为 0，
`while (!tx_done)` 永久轮询。流号、中断名
与句柄成员须一一对应：`Stream7` 对 `hdmatx`、
`Stream5` 对 `hdmarx`，通道号同为 4 不能
作为区分依据。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，115200 8N1 |
| DMA2 Stream7 | USART1 TX | 通道 4，内存到外设，`DMA2_Stream7_IRQHandler` 用 `hdmatx` |
| DMA2 Stream5 | USART1 RX | 通道 4，外设到内存，`DMA2_Stream5_IRQHandler` 用 `hdmarx` |
| 回调 | 完成标志 | `HAL_UART_TxCpltCallback` / `RxCpltCallback` 守卫 `Instance == USART1` |

### 关键参数与调优

- 中断处理函数只做句柄分发，标志置位
  全部放在完成回调里。把置位搬进中断
  函数会绕过 `Instance` 守卫，两个方向
  的完成事件容易串扰。
- 两路 DMA 的中断优先级同为 2，区分
  依据是流号与句柄成员，不是优先级。
  改优先级时保持两路一致，避免接收
  中断长期压过发送完成处理。
- `tx_done` 与 `rx_done` 为 `volatile uint8_t`，
  只置位不复位，本例各支撑一次传输。
  复用发送或接收前须先清 0，否则等待
  循环会立即通过。
- 守卫只比较 `Instance`，不比较句柄
  指针。新增第二个串口时，两个回调的
  守卫都要同步扩充，否则新外设的完成
  事件会误置本例的标志。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；
终端发送满 16 字节后打印 `rx[0]=0x..`、
`rx[1]=0x..` 与 `usart-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 发送完成后永久等待 `tx_done` | `DMA2_Stream7_IRQHandler` 传了 `hdmarx`，Stream7 标志未被清除 | 改为传 `uart_handle.hdmatx` |
| 接收完成后永久等待 `rx_done` | `DMA2_Stream5_IRQHandler` 传了 `hdmatx`，Stream5 标志未被清除 | 改为传 `uart_handle.hdmarx` |
| 其它串口活动误置 `tx_done` | 完成回调漏掉 `Instance == USART1` 守卫 | 恢复守卫后再置标志 |
| 中断进入但回调不触发 | 句柄 `Instance` 与中断流号不匹配 | 核对 `hdmatx` 为 Stream7、`hdmarx` 为 Stream5 |

硬件行为 INCONCLUSIVE：未烧录、未验证 `DMA2_Stream7` 与 `DMA2_Stream5` 中断按 `hdmatx` / `hdmarx` 分流、`Instance == USART1` 守卫隔离完成回调的硬件行为。

## 深度文档（Round 56）

### 原理

本页讲完成标志与等待粒度。`tx_done`
与 `rx_done` 都是文件作用域的
`static volatile uint8_t`，静态初始
化为 0。`main` 先以
`HAL_UART_Transmit_DMA` 发送横幅
`"usart-dma ready\n"`（16 字节），
再进入 `while (!tx_done) { HAL_Delay(10); }`；
DMA2 Stream7 的中断经 `hdmatx` 分发，
`HAL_UART_TxCpltCallback` 在
`Instance == USART1` 时把 `tx_done`
置为 `1U`。横幅 16 字节在 115200
波特率下约需 1.4 ms 上线，实际完成
远早于第一次 10 ms 轮询检查，观测
到的等待由 `HAL_Delay(10)` 的粒度
决定，而不是发送本身。

接收侧同理：阻塞打印 `rx arm` 后，
`HAL_UART_Receive_DMA` 武装
`rx_buffer` 的 16 字节，`rx_done`
只在 16 字节全部收齐时由
`HAL_UART_RxCpltCallback` 置位，
主循环再以同样的 10 ms 步长轮询。
两个标志在本例中各只置位一次，
`main` 从不复位它们，随后打印
`rx[0]` 与 `rx[1]` 并进入空闲循环。
复用发送或接收前若不先把对应标志
清回 0，等待循环会立即通过，打印
的可能是上一批数据。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 / PA10 | USART1 TX / RX | AF7_USART1，115200 8N1 |
| DMA2 Stream7 | USART1 TX | 通道 4，内存到外设，`DMA_NORMAL`，中断用 `hdmatx` |
| DMA2 Stream5 | USART1 RX | 通道 4，外设到内存，`DMA_NORMAL`，中断用 `hdmarx` |
| 标志 | `tx_done` / `rx_done` | `volatile uint8_t`，静态初值 0，回调置 1，主循环从不复位 |

### 关键参数与调优

- 两处等待都用 `HAL_Delay(10)`。
  横幅约 1.4 ms 与 16 字节接收的
  实际耗时都小于轮询步长，等待
  延迟的下限是 10 ms，调优应先
  考虑步长而非波特率。
- `rx_done` 的触发条件是收满
  `sizeof(rx_buffer)` 即 16 字节。
  终端少发一字节时主循环会一直
  轮询，`rx[0]` 与 `rx[1]` 的打印
  不会提前发生。
- 复用任一方向前先清对应标志，
  再重新调用 `HAL_UART_Transmit_DMA`
  或 `HAL_UART_Receive_DMA`。清零
  放在调用之后会把本次完成的标志
  误清，等待循环随之死锁。
- 完成回调的守卫只比较 `Instance`，
  不比较句柄指针。新增串口时两处
  守卫都要同步，否则新外设的完成
  事件会误置本例的标志。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后
`rx arm`；终端发送满 16 字节后打印
`rx[0]=0x..`、`rx[1]=0x..` 与
`usart-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 横幅发出后永久等待 `tx_done` | 发送完成回调未触发，或 `Instance` 守卫未匹配 | 核对 Stream7 中断用 `hdmatx` 与 `USART1` 守卫 |
| 发不足 16 字节后永久等待 `rx_done` | `rx_done` 只在收满 16 字节时置位，部分数据不触发完成 | 补齐 16 字节再判断接收是否正常 |
| 复用发送后立即打印旧数据 | `tx_done` 未清零，等待循环直接通过 | 重新发送前先把 `tx_done` 置 0 |
| 接收完成后 `rx_done` 仍为 0 | Stream5 中断误用 `hdmatx`，完成标志未被清除 | 改为用 `uart_handle.hdmarx` 分发 |

硬件行为 INCONCLUSIVE：未烧录、未验证横幅约 1.4 ms 上线却由 10 ms 轮询决定等待、`rx_done` 只在收满 16 字节后置位、标志不复位时复用等待立即通过的硬件行为。

## 深度文档（Round 58）

### 原理

本页讲横幅发送与接收武装的先后次序。`main` 内声明`static const char banner[] = "usart-dma ready\n";`，随后调用
`HAL_UART_Transmit_DMA(&uart_handle, (uint8_t*)banner, (uint16_t)(sizeof(banner) -1U))`。长度用
`sizeof(banner) - 1U`排除末尾的 `'\0'`，只发字符串本身加换行。发送启动后进入 `while (!tx_done)`等待，每次
`HAL_Delay(10)`，由`HAL_UART_TxCpltCallback`在`Instance == USART1`时把 `tx_done` 置`1U`。两个标志`tx_done` 与
`rx_done`都是文件作用域的`static volatileuint8_t`，本例只用一次，从不复位。

`tx_done` 置位后，主循环先用阻塞`uart_write("rx arm\n")`发出武装提示，再调
`HAL_UART_Receive_DMA(&uart_handle, rx_buffer,sizeof(rx_buffer))`。`rx_buffer` 是文件作用域的
`uint8_t rx_buffer[16]`，长度参数`sizeof(rx_buffer)`即 16。接收启动后进入 `while (!rx_done)`等待，由
`HAL_UART_RxCpltCallback`在 `Instance == USART1`时置`rx_done`。只有收满16字节才完成，部分数据不触发回调。

完成后打印范围只覆盖前两个字节：`uart_write("rx[0]=0x")`加`print_hex(rx_buffer[0])`，再
`uart_write("rx[1]=0x")`加`print_hex(rx_buffer[1])`，最后打印`usart-dma done`。其余14 个字节已由DMA写入
`rx_buffer`，却没有被打印。`print_hex`发两个大写十六进制字符加换行，共 3 字节，与 `rx[0]`的前缀拼成一行。
随后进入`HAL_Delay(100)` 的空闲循环。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | AF7_USART1，推挽，高速，115200 8N1 |
| PA10 | USART1 RX | AF7_USART1，推挽，高速，115200 8N1 |
| DMA2 Stream7 | USART1 TX | 通道 4，内存到外设，字节对齐 |
| DMA2 Stream5 | USART1 RX | 通道 4，外设到内存，字节对齐 |

### 关键参数与调优

- 横幅长度用`sizeof(banner) - 1U`计算。直接用`sizeof(banner)` 会多发一个`'\0'` 字节，串口显示多一个不可见字符。
- `rx arm` 用阻塞`uart_write` 发出，放在`HAL_UART_Receive_DMA`之前。观察者据此知道接收已武装。
- 接收长度固定为16。少发一字节时`rx_done`不置位，主循环持续轮询，两个打印也不会提前发生。
- 两路 DMA 均为`DMA_NORMAL`、字节对齐、`MemInc` 使能、`PeriphInc`禁用、优先级 `DMA_PRIORITY_HIGH`。
- 两个等待步长都是`HAL_Delay(10)`，实际等待由回调置位与10毫秒轮询共同决定。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端发送满16字节后打印`rx[0]=0x..`、`rx[1]=0x..`与`usart-dma done`
。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 横幅后多一个不可见字符 | 发送长度用了 `sizeof(banner)`，把 `'\0'` 也发了 | 改为 `sizeof(banner) - 1U` |
| 发 `rx arm` 后永久等待 | 终端发送不足 16 字节，`rx_done` 未置位 | 补齐 16 字节再判断接收 |
| 只看到前两个接收字节 | 打印范围只覆盖 `rx_buffer[0]` 与 `rx_buffer[1]` | 按 `i = 0` 至 `15` 补打全部字节 |
| 横幅发出后永久等待 `tx_done` | Stream7 中断未分发到 `hdmatx`，回调未触发 | 核对 `DMA2_Stream7_IRQHandler` 与 `USART1` 守卫 |
| 复用接收后立即打印旧数据 | `rx_done` 未清零，等待循环直接通过 | 重新武装前先把 `rx_done` 置 0 |

硬件行为 INCONCLUSIVE：未烧录、未验证横幅用 `sizeof(banner) - 1U` 经DMA2Stream7 发出后 `tx_done` 轮询、`rx arm`
在接收武装前发出、以及收满16字节后只打印 `rx[0]` 与 `rx[1]` 的硬件行为。

## 深度文档（Round 60）

### 原理

本页讲同一 `uart_handle` 上阻塞发送与 DMA 收发的交替。横幅用
`HAL_UART_Transmit_DMA(&uart_handle, (uint8_t *)banner, (uint16_t)(sizeof(banner) - 1U))`
经 DMA2 Stream7 发出，`while (!tx_done)` 每次 `HAL_Delay(10)` 轮询，
`HAL_UART_TxCpltCallback` 在 `Instance == USART1` 时置 `tx_done = 1U`。
横幅发完后，`uart_write("rx arm\n")` 改用阻塞 `HAL_UART_Transmit`，
它内部等待发送完成，`rx arm` 打印完毕才调
`HAL_UART_Receive_DMA(&uart_handle, rx_buffer, sizeof(rx_buffer))` 武装
接收。接收完成由 `HAL_UART_RxCpltCallback` 置 `rx_done`，随后
`print_hex(rx_buffer[0])` 与 `print_hex(rx_buffer[1])` 也走阻塞发送。

两个标志 `tx_done` 与 `rx_done` 都是文件作用域的
`static volatile uint8_t`，本例只用一次，从不复位。完成后进入
`HAL_Delay(100)` 的空闲循环，没有第二次发送或接收的路径。两个 DMA
中断入口分发到 HAL：`DMA2_Stream7_IRQHandler` 调
`HAL_DMA_IRQHandler(uart_handle.hdmatx)`，`DMA2_Stream5_IRQHandler`
调 `HAL_DMA_IRQHandler(uart_handle.hdmarx)`。`HAL_UART_MspInit` 把
`hdmatx` 绑到 DMA2 Stream7 通道 4、`hdmarx` 绑到 DMA2 Stream5 通道 4，
两路均为 `DMA_NORMAL`、字节对齐、`DMA_PRIORITY_HIGH`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | AF7_USART1，推挽，高速，115200 8N1 |
| PA10 | USART1 RX | AF7_USART1，推挽，高速，115200 8N1 |
| DMA2 Stream7 | USART1 TX | 通道 4，内存到外设，字节对齐，优先级 2 |
| DMA2 Stream5 | USART1 RX | 通道 4，外设到内存，字节对齐，优先级 2 |

### 关键参数与调优

- 横幅长度用 `sizeof(banner) - 1U` 排除末尾 `'\0'`。直接用
  `sizeof(banner)` 会多发一个不可见的 0 字节。
- 接收长度固定为 `sizeof(rx_buffer)` 即 16。少发一字节时 `rx_done`
  不置位，主循环持续轮询，打印不会提前发生。
- `rx arm` 用阻塞发送放在 `HAL_UART_Receive_DMA` 之前。观察者据此
  知道接收已武装；把顺序颠倒会让终端先发数据再看到提示。
- 两个等待步长都是 `HAL_Delay(10)`。阻塞打印发生在 DMA 完成后，
  此时 `hdmatx` 不再搬运，同一句柄可安全复用。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端发送满 16 字节后打印
`rx[0]=0x..`、`rx[1]=0x..` 与 `usart-dma done`，之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 横幅后多一个不可见字符 | 发送长度用了 `sizeof(banner)`，把 `'\0'` 也发了 | 改为 `sizeof(banner) - 1U` |
| 发 `rx arm` 后永久等待 | 终端发送不足 16 字节，`rx_done` 未置位 | 补齐 16 字节再判断接收 |
| 只看到前两个接收字节 | 打印范围只覆盖 `rx_buffer[0]` 与 `rx_buffer[1]` | 按 `i = 0` 至 `15` 补打全部字节 |
| 横幅发出后永久等待 `tx_done` | Stream7 中断未分发到 `hdmatx`，回调未触发 | 核对 `DMA2_Stream7_IRQHandler` 与 `USART1` 守卫 |
| 复用接收后立即打印旧数据 | `rx_done` 未清零，等待循环直接通过 | 重新武装前先把 `rx_done` 置 0 |

构建 VERIFIED（Round 35）。硬件行为 INCONCLUSIVE：未烧录、未验证
横幅经 DMA2 Stream7 发出后阻塞 `rx arm` 与 DMA 接收在同一
`uart_handle` 上的交替、`rx_done` 单次置位后进入空闲循环的硬件行为。

## 深度文档（Round 61）

### 原理

本页讲初始化与 DMA 绑定时序。`uart_init` 在 `main.c` 里先把
PA9 与 PA10 配成 AF7_USART1 推挽高速，再填 `uart_handle.Init`
并调 `HAL_UART_Init`。`HAL_UART_Init` 内部触发的
`HAL_UART_MspInit` 才使能 `USART1` 与 `GPIOA` 时钟，初始化
DMA2 Stream7 与 Stream5 并绑定 `uart->hdmatx` 与 `uart->hdmarx`，
最后使能两个中断。`main` 里的 `HAL_UART_Transmit_DMA` 与
`HAL_UART_Receive_DMA` 都在绑定完成之后才合法调用。

`HAL_MspInit` 只使能 `GPIOA` 与 `DMA2` 时钟，两个 DMA 句柄
`dma_tx` 与 `dma_rx` 是 `stm32f4xx_hal_msp.c` 的文件作用域静态量。
`main` 用 `static const char banner[]` 发横幅，长度取
`sizeof(banner) - 1U` 排除末尾 `'\0'`；`rx_buffer[16]` 是文件
作用域静态量，上电时为零。`tx_done` 与 `rx_done` 都是
`static volatile uint8_t`，只在对应回调里置 1，从不复位，
本例只收发一次，之后进入 `HAL_Delay(100)` 的空闲循环。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `uart_init` 配 AF7_USART1，推挽，高速，115200 8N1 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| DMA2 Stream7 | USART1 TX | `HAL_UART_MspInit` 配通道 4，内存到外设，优先级 2 |
| DMA2 Stream5 | USART1 RX | 通道 4，外设到内存，优先级 2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 与 `DMA2` 时钟 |

### 关键参数与调优

- GPIO 在 `HAL_UART_Init` 之前配置，DMA 绑定在 `HAL_UART_Init`
  触发的 MSP 回调里完成。调换顺序会让 DMA 句柄为空时就启动传输。
- 横幅长度用 `sizeof(banner) - 1U`。用 `sizeof(banner)` 会多发
  一个不可见的 0 字节。
- 接收长度固定为 `sizeof(rx_buffer)` 即 16 字节。少发一字节时
  `rx_done` 不置位，`while (!rx_done)` 持续等待。
- 两个 DMA 均为 `DMA_NORMAL`、字节对齐、`DMA_PRIORITY_HIGH`，
  中断优先级均为 2。`rx_buffer` 未显式清零，依赖静态零初始化。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端发送满 16 字节后
打印 `rx[0]=0x..`、`rx[1]=0x..` 与 `usart-dma done`，之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 横幅发送后永久等待 | `hdmatx` 未绑定，Stream7 中断未分发 | 核对 `HAL_UART_MspInit` 的绑定与 `DMA2_Stream7_IRQHandler` |
| 横幅后多一个不可见字符 | 发送长度用了 `sizeof(banner)` | 改为 `sizeof(banner) - 1U` |
| 发 `rx arm` 后永久等待 | 终端发送不足 16 字节，`rx_done` 未置位 | 补齐 16 字节再判断接收 |
| `rx[0]` 为 `0x00` | `rx_buffer` 静态零初始化且 DMA 未写入 | 确认接收 DMA 已武装并收到满 16 字节 |
| 只看到前两个接收字节 | 打印只覆盖 `rx_buffer[0]` 与 `rx_buffer[1]` | 按 `i = 0` 至 `15` 补打全部字节 |

构建 VERIFIED（Round 35）。硬件行为 INCONCLUSIVE：未烧录、未验证
`HAL_UART_Init` 触发 MSP 绑定 DMA 句柄的时序、横幅经 DMA2
Stream7 发出后 `rx_buffer` 的静态零初始化与满 16 字节接收的
硬件行为、以及 `tx_done` 与 `rx_done` 单次置位后进入空闲循环的硬件行为。

## 深度文档（Round 62）

### 原理

本页讲无超时的轮询等待与标志单次性。`tx_done` 与 `rx_done` 都是
文件作用域的 `static volatile uint8_t`，只在 `HAL_UART_TxCpltCallback`
与 `HAL_UART_RxCpltCallback` 且 `Instance == USART1` 时置 1，从不复位。
横幅经 DMA 发出后 `while (!tx_done)` 每轮 `HAL_Delay(10)` 轮询，
接收武装后 `while (!rx_done)` 同样每轮 `HAL_Delay(10)` 轮询；两个
循环都没有超时计数，也没有 `HAL_UART_ErrorCallback`，DMA 错误或
终端少发一字节都会让程序停在同一循环里。`uart_write` 的阻塞打印
（`rx arm`、结果标签）与 DMA 传输交替使用同一 `uart_handle`，
阻塞发送内部等待完成，`print_hex` 用 `char buf[3]` 存放两半字节
与 `'\n'` 并直接 `HAL_UART_Transmit` 发 3 字节。接收完成后只打印
`rx_buffer[0]` 与 `rx_buffer[1]`，`rx_buffer[2]` 至 `rx_buffer[15]`
已收到但从不打印；之后进入 `HAL_Delay(100)` 的空闲循环。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `uart_init` 配 AF7_USART1，推挽，高速，115200 8N1 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| DMA2 Stream7 | USART1 TX | `HAL_UART_MspInit` 配通道 4，内存到外设，优先级 2 |
| DMA2 Stream5 | USART1 RX | 通道 4，外设到内存，优先级 2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 与 `DMA2` 时钟 |

### 关键参数与调优

- 接收长度固定为 `sizeof(rx_buffer)` 即 16 字节；`rx_done` 只在
  收满 16 字节后置位，少发一字节等待即无限期。
- 横幅长度用 `sizeof(banner) - 1U` 排除末尾 `'\0'`；`banner` 是
  `main` 内的 `static const` 数组，`rx_buffer` 是文件作用域静态量。
- 两个等待步长都是 `HAL_Delay(10)`，空闲循环 `HAL_Delay(100)`；
  轮询粒度决定完成后的最长额外等待约 10 ms。
- `tx_done` 与 `rx_done` 不复位，当前单次收发流程不可重复执行；
  重新武装前不先清零，等待循环会立即通过。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端发送满 16 字节后
打印 `rx[0]=0x..`、`rx[1]=0x..` 与 `usart-dma done`，之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 发 `rx arm` 后永久等待 | 终端发送不足 16 字节，`rx_done` 未置位且无超时 | 补齐 16 字节；确认等待循环没有超时退出 |
| 横幅后永久等待 `tx_done` | DMA 错误无错误回调，等待循环无超时 | 核对 Stream7 中断分发与回调守卫 |
| 只看到前两个接收字节 | 打印只覆盖 `rx_buffer[0]` 与 `rx_buffer[1]` | 按 `i = 0` 至 `15` 补打全部字节 |
| 第二次收发立即打印旧数据 | `rx_done` 未复位，等待循环直接通过 | 重新武装前先把 `rx_done` 置 0 |

构建 VERIFIED（Round 35）。硬件行为 INCONCLUSIVE：未烧录、未验证
无超时 `while (!tx_done)` 与 `while (!rx_done)` 轮询在 DMA 错误或
短发送下的实际停滞表现、标志不复位时流程不可重复的硬件行为、
以及 `rx_buffer[2]` 至 `rx_buffer[15]` 收到后不打印的硬件行为。

## 深度文档（Round 63）

### 原理

本页讲 MSP 侧 DMA 绑定与中断分工。`HAL_MspInit` 只使能 `GPIOA`
与 `DMA2` 时钟。`HAL_UART_MspInit` 只处理 `USART1`：先使能
`USART1` 与 `GPIOA` 时钟，再初始化 `dma_tx`（`DMA2_Stream7`、
通道 `4`、内存到外设）与 `dma_rx`（`DMA2_Stream5`、通道 `4`、
外设到内存），绑定到 `uart->hdmatx` 与 `uart->hdmarx`，并使能
`DMA2_Stream7_IRQn` 与 `DMA2_Stream5_IRQn`，优先级都是 `(2U, 0U)`。
两路 DMA 都取字节对齐、`PeriphInc` 禁用、`MemInc` 启用、
`DMA_NORMAL`、`DMA_PRIORITY_HIGH`、FIFO 禁用且阈值
`DMA_FIFO_THRESHOLD_FULL`、突发均为 `SINGLE`。PA9 与 PA10 的
GPIO 仍在 `main.c` 的 `uart_init` 里先配好，`HAL_UART_Init` 触发
MSP 绑定之后才调 `HAL_UART_Transmit_DMA` 与
`HAL_UART_Receive_DMA`。中断入口 `DMA2_Stream7_IRQHandler` 与
`DMA2_Stream5_IRQHandler` 分别把 `hdmatx` 与 `hdmarx` 交给
`HAL_DMA_IRQHandler`，`USART1_IRQn` 从未使能，收发完成靠 DMA
中断回调置 `tx_done` 与 `rx_done`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `uart_init` 配 AF7_USART1，推挽，高速，115200 8N1 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| DMA2 Stream7 | USART1 TX | `HAL_UART_MspInit` 配通道 4，内存到外设，优先级 2 |
| DMA2 Stream5 | USART1 RX | 通道 4，外设到内存，优先级 2 |
| `HAL_MspInit` | 时钟 | 只使能 `GPIOA` 与 `DMA2` 时钟 |

### 关键参数与调优

- 两路 DMA 共用通道 `4`，靠 Stream 区分方向：Stream7 发、
  Stream5 收；方向字段必须与 Stream 一一对应。
- 两个 DMA 中断的优先级都是 `(2U, 0U)`，子优先级不区分
  发与收；`USART1_IRQn` 不使能，串口中断路径不参与收发。
- FIFO 禁用时阈值仍写 `DMA_FIFO_THRESHOLD_FULL`，`MemBurst`
  与 `PeriphBurst` 均为 `SINGLE`，一次搬一个字节。
- `dma_tx` 与 `dma_rx` 是 MSP 文件作用域静态量，绑定发生在
  `HAL_UART_Init` 触发的 MSP 回调里，早于任何 DMA 收发调用。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端发送满 16 字节后
打印 `rx[0]=0x..`、`rx[1]=0x..` 与 `usart-dma done`，之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 发收方向颠倒 | Stream7 与 Stream5 的方向字段互换 | 恢复 Stream7 内存到外设、Stream5 外设到内存 |
| DMA 完成回调不触发 | 某个 DMA 中断未设优先级或未使能 | 核对 Stream7 与 Stream5 都取 `(2U, 0U)` 并使能 |
| 传输前 `hdmatx` 为空 | 绑定放在 `HAL_UART_Init` 之后 | 保持绑定在 `HAL_UART_MspInit` 里完成 |
| 以为缺 `USART1_IRQn` | 收发靠 DMA 中断，串口中断从未使能 | 保持不使能 `USART1_IRQn`，核对 DMA 中断分发 |

构建 VERIFIED（Round 35）。
硬件行为 INCONCLUSIVE：未烧录、未验证 DMA2 Stream7 与 Stream5 共用通道 4 时方向绑定的硬件行为、两个 DMA 中断统一取优先级 `(2U, 0U)` 的硬件行为、以及 `USART1_IRQn` 未使能时收发完全靠 DMA 中断回调的硬件行为。

## 深度文档（Round 64）

### 原理

本页讲接收缓冲长度、横幅长度计算与阻塞与 DMA 的混用。
`rx_buffer` 是 16 字节静态数组，`HAL_UART_Receive_DMA`
以 `sizeof(rx_buffer)` 为长度接收，终端发送满 16 字节
后 `HAL_UART_RxCpltCallback` 置 `rx_done`。横幅
`static const char banner[] = "usart-dma ready\n"` 以
`sizeof(banner) - 1U` 发 DMA 发送，减 1 排除结尾的
`'\0'`，只发可见字符与换行。

两个完成等待都用 `while (!tx_done) HAL_Delay(10)` 与
`while (!rx_done) HAL_Delay(10)`，粒度都是 10 毫秒。
`uart_write` 与 `print_hex` 走阻塞 `HAL_UART_Transmit`，
`HAL_MAX_DELAY` 等待发送完成。流程是先 DMA 发横幅，
再阻塞打印 `rx arm`，DMA 接收 16 字节后阻塞打印
`rx[0]` 与 `rx[1]`，其余 14 字节不输出，最后进入
`for (;;) HAL_Delay(100)` 的空闲循环。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `uart_init` 配 AF7_USART1，推挽，高速，115200 8N1 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| `HAL_MspInit` | 时钟 | 使能 `GPIOA` 与 `DMA2` 时钟 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 接收长度固定 16 字节，`rx_done` 只在满 16 字节后
  置位；少发一字节会一直停在等待循环。
- 横幅长度用 `sizeof(banner) - 1U`，改字符串时长度
  自动跟随；改成写死数值会让横幅截断或多发 `'\0'`。
- 等待粒度 10 毫秒，`tx_done` 与 `rx_done` 只在
  `HAL_UART_TxCpltCallback` 与 `HAL_UART_RxCpltCallback`
  且实例为 `USART1` 时置 1。
- 阻塞写与 DMA 混用：横幅与接收走 DMA，`rx arm` 与
  结果打印走阻塞发送；阻塞写不等待 `tx_done`。
- 只打印 `rx[0]` 与 `rx[1]`，`rx_buffer[2]` 至
  `rx_buffer[15]` 收到后不输出，演示只校验首两字节。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端发送满
16 字节后打印 `rx[0]=0x..`、`rx[1]=0x..` 与
`usart-dma done`，之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 横幅末尾多一个空字节 | 长度改成 `sizeof(banner)` | 恢复减 1 排除 `'\0'` |
| 终端少发字节后一直无输出 | 接收长度为 16，`rx_done` 未置位 | 补满 16 字节，等待粒度为 10 毫秒 |
| 结果打印与接收互相等待 | 阻塞写被改成 DMA 而未等 `tx_done` | 保持 `rx arm` 与结果走阻塞发送 |
| 只能看到前两个字节 | 只打印 `rx[0]` 与 `rx[1]` | 属于演示范围，需要时补打印其余字节 |
| 波特率不匹配无横幅 | USART1 未配 115200 8N1 | 核对 `uart_init` 与 PA9 / PA10 的 AF7 |

构建 VERIFIED（Round 35）。
硬件行为 INCONCLUSIVE：未烧录、未验证 16 字节接收长度与 `sizeof(banner) - 1U` 横幅长度的硬件行为、10 毫秒完成等待粒度下阻塞写与 DMA 混用的硬件行为、以及只打印 `rx[0]` 与 `rx[1]` 时其余字节的硬件行为。

## 深度文档（Round 65）

### 原理

本页讲 MSP 中的 DMA 对称配置与单发标志语义。
`HAL_MspInit` 使能 `GPIOA` 与 `DMA2` 时钟；
`HAL_UART_MspInit` 只使能 USART1 与 `GPIOA`
时钟，引脚配置在 `main.c` 的 `uart_init` 中。
DMA 配置在 MSP：TX 用 DMA2 Stream7、RX 用
DMA2 Stream5，两者都用通道 4，字节对齐，
`PeriphInc` 关闭、`MemInc` 打开，模式
`DMA_NORMAL`，优先级 `DMA_PRIORITY_HIGH`，
FIFO 关闭，突发均为 `SINGLE`。两个流的 NVIC
优先级都是 `(2U, 0U)`，句柄链接为 `uart->hdmatx`
与 `uart->hdmarx`。

`tx_done` 与 `rx_done` 都是静态 `volatile`，初值
0，只在各自回调且实例为 `USART1` 时置 1，代码
从不复位。流程为单发：DMA 发 16 字节横幅
`usart-dma ready\n`，等待 `tx_done`；阻塞打印
`rx arm`；DMA 接收 16 字节，等待 `rx_done`；
阻塞打印 `rx[0]` 与 `rx[1]`；进入
`for (;;) HAL_Delay(100)` 的空闲循环。横幅长度
用 `sizeof(banner) - 1U`，减去结尾的 `'\0'`。
`rx_buffer` 是 16 字节静态数组，`HAL_UART_Receive_DMA`
以 `sizeof(rx_buffer)` 为长度。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `uart_init` 配 AF7_USART1，推挽，高速，115200 8N1 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| DMA2 Stream7 / Stream5 | USART1 TX / RX | 通道 4，字节对齐，优先级 `(2U, 0U)` |
| `HAL_MspInit` | 时钟 | 使能 `GPIOA` 与 `DMA2` 时钟 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |

### 关键参数与调优

- DMA 配置只在 MSP 的 `HAL_UART_MspInit` 中完成；
  改流或通道时要同时改 `DMA2_Stream7_IRQHandler`
  与 `DMA2_Stream5_IRQHandler` 的分发。
- `tx_done` 与 `rx_done` 不复位使本例为单发；
  再次收发前要先复位标志，否则等待循环立即
  通过并打印未更新的缓冲。
- 阻塞写与 DMA 交替使用：横幅与接收走 DMA，
  `rx arm` 与结果打印走阻塞 `HAL_UART_Transmit`。
- 接收长度固定 16 字节，`rx_done` 只在满 16
  字节后置位。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`；终端发送满
16 字节后打印 `rx[0]=0x..`、`rx[1]=0x..` 与
`usart-dma done`，之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 发送少于 16 字节后无输出 | `rx_done` 只在满 16 字节后置位 | 补满 16 字节 |
| 再次收发时立即打印旧数据 | `tx_done` 与 `rx_done` 从未复位 | 收发前复位两个标志 |
| DMA 中断不进入回调 | 流或通道改动后分发未同步 | 核对 Stream7 与 Stream5 的 IRQ 分发 |
| 横幅末尾多一个空字节 | 长度改成 `sizeof(banner)` | 恢复减 1 排除 `'\0'` |
| 只能看到前两个字节 | 只打印 `rx[0]` 与 `rx[1]` | 属于演示范围，需要时补打印其余字节 |

构建 VERIFIED（Round 35）。
硬件行为 INCONCLUSIVE：未烧录、未验证 DMA2 Stream7 与 Stream5 通道 4 配置下横幅发送与 16 字节接收的硬件行为、单发 `tx_done` 与 `rx_done` 标志在真实中断下的硬件行为、以及只打印前两字节时其余字节的硬件行为。

## 深度文档（Round 66）

### 原理

本页讲单发流程的字节数、阻塞打印与 DMA
的交替使用。`main` 先用
`HAL_UART_Transmit_DMA` 发横幅
`usart-dma ready\n`，长度用
`sizeof(banner) - 1U` 减去结尾的 `'\0'`，
共 16 字节；等待 `tx_done` 后阻塞打印
`rx arm`，再用 `HAL_UART_Receive_DMA`
武装 `rx_buffer` 的 16 字节，等待
`rx_done` 后打印 `rx[0]` 与 `rx[1]`，最后
进入 `for (;;) HAL_Delay(100)` 的空闲
循环。`tx_done` 与 `rx_done` 只在各自
回调且实例为 `USART1` 时置 1，代码从不
复位，整个流程只运行一次。

`uart_write` 用阻塞 `HAL_UART_Transmit`
与 DMA 传输共用同一 `uart_handle`，安全
性来自严格顺序：DMA 传输完成并等待
标志后再做阻塞打印。`print_hex` 发三个
字节：高半字节、低半字节与 `'\n'`。
接收没有超时与空闲行检测，少于 16 字节
时 `rx_done` 不会置位；`rx_buffer` 的
第 3 至第 16 字节收到后不打印。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| DMA | TX / RX | DMA2 Stream7 / Stream5，通道 4，`DMA_NORMAL`，优先级 HIGH |
| NVIC | 中断优先级 | DMA2 Stream7 与 Stream5 均为 `(2U, 0U)` |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 横幅与接收缓冲都固定为 16 字节；改动
  接收长度时同步改动 `rx_buffer` 尺寸与
  `HAL_UART_Receive_DMA` 的长度参数。
- 两个 DMA 流均为 `DMA_NORMAL`、字节
  对齐、FIFO 关闭、突发 `SINGLE`；改动
  模式前先确认 HAL 的完成回调语义。
- 流程单发且标志不复位；需要重复收发
  时必须在每次传输前清 `tx_done` 与
  `rx_done`。
- 串口参数固定 115200 8N1；接收端发送
  数据时按同一波特率发送满 16 字节。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后
`rx arm`；发送 16 字节后打印
`rx[0]=0x` 加两位大写十六进制、
`rx[1]=0x` 加两位大写十六进制，
最后 `usart-dma done`。例如发送
`0123456789ABCDEF` 时 `rx[0]=0x30`、
`rx[1]=0x31`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 停在 `rx arm` 不再输出 | 发送字节少于 16，`rx_done` 未置位 | 发送满 16 字节，确认 115200 8N1 与共地 |
| 停在横幅后无 `rx arm` | `tx_done` 未置位，DMA 发送中断未触发 | 检查 DMA2 Stream7 中断使能与 `HAL_UART_TxCpltCallback` |
| `rx[0]`、`rx[1]` 与发送内容不符 | 字节数不足导致缓冲区未满或波特率不符 | 按 16 字节发送并核对波特率，复位后重试 |
| 串口无输出 | PA9 未接串口适配器 TX 或波特率不符 | 确认 115200 8N1 与共地，检查 `uart_init` 的 AF7 配置 |

构建 VERIFIED（Round 35）。
硬件行为 INCONCLUSIVE：未烧录、未验证横幅 16 字节 DMA 发送的硬件行为、少于 16 字节时 `rx_done` 的硬件行为、以及阻塞打印与 DMA 交替在真实中断下的硬件行为。

## 深度文档（Round 67）

### 原理

本页讲 DMA 流的配置
分工、单发流程的边界
与阻塞打印的顺序保证。
`HAL_UART_MspInit`
配置两个 DMA 流：发送
DMA2 Stream7、通道 4、
内存到外设；接收 DMA2
Stream5、通道 4、外设
到内存。两者都为
`DMA_NORMAL`、优先级
HIGH、FIFO 关闭、突发
`SINGLE`、字节对齐、
外设不增量、内存增量，
NVIC 优先级都是
`(2U, 0U)`。PA9/PA10
的 GPIO 配置在 `main.c`
的 `uart_init` 里，MSP
只使能 USART1、GPIOA
与 DMA2 时钟。

`main` 的流程单发：
先用 `HAL_UART_Transmit_DMA`
发横幅 `usart-dma ready\n`，
长度为 `sizeof(banner) - 1U`
即 16 字节；轮询
`tx_done`（间隔 10 ms）
后阻塞打印 `rx arm`，
再用 `HAL_UART_Receive_DMA`
武装 16 字节的 `rx_buffer`，
轮询 `rx_done` 后只打印
`rx[0]` 与 `rx[1]`，进入
`HAL_Delay(100)` 的空闲
循环。`tx_done` 与
`rx_done` 只在各自回调
且实例为 `USART1` 时置
1，代码从不复位。阻塞
打印与 DMA 共用同一
`uart_handle`，安全靠
严格顺序：DMA 完成并
轮询到标志后再做阻塞
发送。接收没有超时与
空闲行检测，少于 16
字节时 `rx_done` 不置
位；第 17 个及之后的
字节不接收，`rx_buffer`
第 2 至第 15 字节收到
后不打印。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| DMA | TX / RX | DMA2 Stream7 / Stream5，通道 4，`DMA_NORMAL`，优先级 HIGH |
| NVIC | 中断优先级 | DMA2 Stream7 与 Stream5 均为 `(2U, 0U)` |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 横幅与接收缓冲都固定
  16 字节；改接收长度
  时同步改 `rx_buffer`
  尺寸与 `HAL_UART_Receive_DMA`
  的长度参数。
- 两个 DMA 流均为
  `DMA_NORMAL` 单发；
  重复收发必须在每次
  传输前清 `tx_done` 与
  `rx_done` 并重新武装。
- 串口固定 115200 8N1；
  接收端发送数据时按
  同一波特率发送满
  16 字节。
- `HAL_UART_Init` 的
  返回值不检查，等待
  循环无超时。

### 预期输出与故障排查

预期输出：`usart-dma ready`，
随后 `rx arm`；发送满
16 字节后打印 `rx[0]=0x`
与 `rx[1]=0x` 各两位
大写十六进制，最后
`usart-dma done`。例如
发送 `0123456789ABCDEF`
时 `rx[0]=0x30`、
`rx[1]=0x31`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 停在 `rx arm` 不再输出 | 发送字节少于 16，`rx_done` 未置位 | 发送满 16 字节，确认 115200 8N1 与共地 |
| 发送超过 16 字节后无反应 | DMA 已在 16 字节完成，剩余字节不接收 | 按 16 字节发送，复位后重试 |
| 停在横幅后无 `rx arm` | `tx_done` 未置位，DMA 发送中断未触发 | 检查 DMA2 Stream7 中断使能与 `HAL_UART_TxCpltCallback` |
| `rx[0]`、`rx[1]` 与发送内容不符 | 字节数不足或波特率不符 | 按 16 字节发送并核对波特率，复位后重试 |

构建 VERIFIED（Round 35）。
硬件行为 INCONCLUSIVE：未烧录、未验证 DMA 流配置在真实中断下的硬件行为、单发标志不复位时流程边界的硬件行为、以及超过 16 字节时多余字节的处理。
## 深度文档（Round 68）

### 原理

本页讲横幅长度、
线上的时间预算与
接收字节的去向。
横幅 `usart-dma ready\n`
共 16 字节，`main` 用
`sizeof(banner) - 1U`
取长度。115200 8N1
每字节 10 位，16
字节在空中约
1.39 ms；`HAL_UART_
Transmit_DMA` 返回
后主循环用 `HAL_Delay(10)`
轮询 `tx_done`，观测
等待由 10 ms 粒度
决定。接收同样武装
16 字节，轮询 `rx_done`
后只打印 `rx[0]` 与
`rx[1]`，`rx_buffer[2]`
至 `rx_buffer[15]` 收
到后不打印、不检查。

`HAL_UART_Transmit_DMA`
与 `HAL_UART_Receive_DMA`
的返回值不检查。
代码没有 `HAL_UART_
ErrorCallback`，过量
接收、帧错等错误
不处理；两个中断
处理函数只调用
`HAL_DMA_IRQHandler`。
`USART1_IRQn` 未使
能，串口不走中断
接收，全部靠 DMA
与回调置位。`tx_done`
与 `rx_done` 为
`volatile uint8_t`，
只置 1 不复位；主
循环完成一次收发
后进入 `HAL_Delay(100)`
空闲循环。`print_hex`
输出两位大写十六
进制加换行。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| DMA | TX / RX | DMA2 Stream7 / Stream5，通道 4，`DMA_NORMAL`，优先级 HIGH |
| NVIC | 中断优先级 | DMA2 Stream7 与 Stream5 均为 `(2U, 0U)` |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 16 字节在 115200
  8N1 下空中约
  1.39 ms；轮询
  粒度 10 ms 决定
  观测等待。
- 只打印 `rx[0]` 与
  `rx[1]`；校验整帧
  时补打印其余
  14 字节。
- `USART1_IRQn` 未
  使能；串口错误
  无回调处理，
  需时补
  `HAL_UART_ErrorCallback`。
- `tx_done` 与 `rx_done`
  不复位；重复收发
  必须先清标志。

### 预期输出与故障排查

预期输出：`usart-dma ready`，
随后 `rx arm`；发送满
16 字节后打印 `rx[0]=0x`
与 `rx[1]=0x` 各两位
大写十六进制，最后
`usart-dma done`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 横幅后无 `rx arm` | `tx_done` 未置位，DMA 发送中断未触发 | 检查 DMA2 Stream7 中断与完成回调 |
| 只看到首两字节 | 代码只打印 `rx[0]` 与 `rx[1]` | 需要整帧时补打印其余字节 |
| 发送 16 字节后仍卡住 | `rx_done` 未置位，字节数不足或波特率不符 | 按 16 字节发送，核对 115200 8N1 |
| 串口错误无任何提示 | 无错误回调，`USART1_IRQn` 未使能 | 补错误回调或改中断接收再查 |

构建 VERIFIED（Round 35）。
硬件行为 INCONCLUSIVE：未烧录、未验证 16 字节空中时间与轮询粒度的硬件行为、未打印字节的硬件行为、以及无错误回调时的硬件行为。

## 深度文档（Round 69）

### 原理

本页讲主机侧的操作流程。USART1 用 DMA 发送横幅 `usart-dma ready\n`，共 16 字节，发送完成回调置 `tx_done`。随后固件打印 `rx arm` 并武装一次 16 字节的 DMA 接收，接收完成回调置 `rx_done`。主机需要在这一刻之后从同一串口发送恰好 16 个字节，固件收到后只打印 `rx[0]` 与 `rx[1]` 的十六进制值，再打印 `usart-dma done`，然后进入空闲循环。`rx_buffer[2]` 至 `rx_buffer[15]` 收到后不打印。

这是单发流程：`tx_done` 与 `rx_done` 只置 1 不复位，`HAL_UART_Transmit_DMA` 与 `HAL_UART_Receive_DMA` 的返回值不检查，代码没有错误回调。少于 16 个字节时接收不会完成，多于 16 个字节时超出的字节不进入缓冲，完成后也不再接收。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| DMA | TX / RX | DMA2 Stream7 / Stream5，通道 4，`DMA_NORMAL`，优先级 HIGH，NVIC 优先级 `(2U, 0U)` |
| 串口 | 收发 | 115200 8N1，无流控 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

注意本例用的是 USART1（PA9/PA10），与 USART2（PA2/PA3）的其他实例不同。DMA 流绑定在 `stm32f4xx_hal_msp.c` 的 `HAL_UART_MspInit` 中完成，`USART1_IRQn` 未使能，接收靠 DMA 中断与回调。八个实例中没有 `SystemClock_Config`。

### 关键参数与调优

- 接收长度由 `sizeof(rx_buffer)` 决定，当前为 16 字节；横幅长度也是 16 字节，二者是巧合。改缓冲尺寸时发送长度与打印范围要分开核对。
- 115200 8N1 下每字节 10 位，16 字节在空中约 1.39 ms；轮询用 `HAL_Delay(10)`，观测等待由 10 ms 粒度决定。
- 两个 DMA 流均为 `DMA_NORMAL` 单发模式，`FIFOMode` 为关闭，`FIFOThreshold` 的 `FULL` 设置不参与传输。
- 打印用阻塞发送 `HAL_UART_Transmit`，与 DMA 发送共用同一串口，但只在 DMA 流程完成后执行。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`。主机发送 16 个字节后，固件打印 `rx[0]=0x` 加两位大写十六进制、`rx[1]=0x` 加两位大写十六进制，最后 `usart-dma done`，此后不再有输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 停在 `rx arm` 不动 | 主机发送少于 16 个字节，接收未完成 | 发送恰好 16 个字节后再观察 |
| 发了 16 个字节仍无 `done` | 发送到了 USART2 引脚而非 USART1 | 按引脚表核对 PA9/PA10 |
| `rx[0]` 与 `rx[1]` 以外无输出 | 代码只打印前两个字节 | 需要整帧时补打印其余字节 |
| 第二次发送无反应 | 接收已完成并进入空闲循环 | 本例为单发流程，复位后重新开始 |
| 串口无横幅 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA9 与 115200 8N1 |

构建 VERIFIED（Round 35）。
硬件行为 INCONCLUSIVE：未烧录、未验证 16 字节 DMA 接收在真实串口下的硬件行为、少于或多于 16 字节时的硬件行为、以及单发流程的硬件行为。

## 深度文档（Round 70）

### 原理

本页讲中断分工、武装时序与完成信号的来源。USART1 的发送与接收各用一条 DMA 流：DMA2 Stream7 负责发送，DMA2 Stream5 负责接收，两条流都用通道 4，靠流号区分请求。`USART1_IRQn` 未使能，接收靠 DMA 中断与回调；`HAL_UART_TxCpltCallback` 与 `HAL_UART_RxCpltCallback` 只在实例为 USART1 时置 `tx_done` 与 `rx_done`，代码没有 `HAL_UART_ErrorCallback`，`HAL_UART_Transmit_DMA` 与 `HAL_UART_Receive_DMA` 的返回值也不检查。发送横幅 `usart-dma ready\n` 共 16 字节，长度取 `sizeof(banner) - 1U`；接收缓冲 `rx_buffer` 也是 16 字节，接收长度取 `sizeof(rx_buffer)`。

武装时序决定丢字节边界：固件先用 DMA 发横幅，等 `tx_done`，再阻塞打印 `rx arm`，然后才调用 `HAL_UART_Receive_DMA` 武装接收。主机在 `rx arm` 打印之前发来的字节不进入缓冲，接收没有空闲线处理。接收完成后只打印 `rx[0]` 与 `rx[1]`，`rx_buffer[2]` 至 `rx_buffer[15]` 不打印；打印用阻塞发送，与 DMA 发送共用同一串口，但只在 DMA 流程完成后执行。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| DMA | TX / RX | DMA2 Stream7 / Stream5，通道 4，`DMA_NORMAL`，优先级 HIGH，NVIC 优先级 `(2U, 0U)` |
| 串口 | 收发 | 115200 8N1，无流控 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

注意本例用的是 USART1（PA9/PA10），与 USART2（PA2/PA3）的其他实例不同。GPIO 引脚在 `main.c` 的 `uart_init` 中配置，DMA 流绑定在 `stm32f4xx_hal_msp.c` 的 `HAL_UART_MspInit` 中完成。八个实例中没有 `SystemClock_Config`。

### 关键参数与调优

- 接收长度由 `sizeof(rx_buffer)` 决定，当前为 16 字节；横幅长度也是 16 字节，二者是巧合。改缓冲尺寸时发送长度与打印范围要分开核对。
- 115200 8N1 下每字节 10 位，16 字节在空中约 1.39 ms；轮询用 `HAL_Delay(10)`，观测等待由 10 ms 粒度决定。
- 两个 DMA 流均为 `DMA_NORMAL` 单发模式，`FIFOMode` 为关闭，`FIFOThreshold` 的 `FULL` 设置不参与传输。
- `tx_done` 与 `rx_done` 只置 1 不复位，流程完成后进入 `HAL_Delay(100)` 空闲循环，不再接收。

### 预期输出与故障排查

预期输出：`usart-dma ready`，随后 `rx arm`。主机发送 16 个字节后，固件打印 `rx[0]=0x` 加两位大写十六进制、`rx[1]=0x` 加两位大写十六进制，最后 `usart-dma done`，此后不再有输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 停在 `rx arm` 不动 | 主机发送少于 16 个字节，接收未完成 | 发送恰好 16 个字节后再观察 |
| 发了 16 个字节仍无 `done` | 发送到了 USART2 引脚而非 USART1 | 按引脚表核对 PA9/PA10 |
| `rx[0]` 与 `rx[1]` 以外无输出 | 代码只打印前两个字节 | 需要整帧时补打印其余字节 |
| 第二次发送无反应 | 接收已完成并进入空闲循环 | 本例为单发流程，复位后重新开始 |
| 串口无横幅 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA9 与 115200 8N1 |

构建 VERIFIED（Round 35）。
硬件行为 INCONCLUSIVE：未烧录、未验证 DMA 中断分工与武装时序在真实串口下的硬件行为、少于或多于 16 字节时的硬件行为、以及单发流程的硬件行为。

## 深度文档（Round 71）

### 原理

本页讲轮询粒度与传输时间的量级差、双流共用通道与无 UART 中断处理函数。横幅 `usart-dma ready\n` 共 16 字节，115200 8N1 下每字节 10 位，线上耗时约 160 / 115200 = 1.39 ms。主循环以 `HAL_Delay(10)` 轮询 `tx_done`，完成标志到拉起检查之间最多多等 10 ms，轮询粒度约为传输时间的 7 倍。接收 16 字节同样约 1.39 ms，`rx_done` 的轮询余量与发送相同。发送与接收共用 DMA 通道 4：`HAL_UART_MspInit` 把 TX 配到 DMA2 Stream7、RX 配到 DMA2 Stream5，`DMA_NORMAL` 模式、优先级 HIGH、FIFO 关闭，逐字节搬运。本文件没有 `USART1_IRQHandler`，只有 `DMA2_Stream7_IRQHandler` 与 `DMA2_Stream5_IRQHandler` 两个中断处理函数，分别调用 `HAL_DMA_IRQHandler`。完成回调经 DMA 中断链到达，UART 自身的错误标志（溢出、帧错误）没有任何处理函数服务，`rx_done` 只表示 DMA 搬满 16 字节。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | 同上，AF7_USART1 |
| DMA | 发送 / 接收 | DMA2 Stream7 / Stream5，通道 4，字节对齐，`DMA_NORMAL`，优先级 HIGH，FIFO 关闭 |
| 串口 | 调试输出 | 115200 8N1，无流控 |

`HAL_MspInit` 使能 GPIOA 与 DMA2 时钟，`HAL_UART_MspInit` 使能 USART1 时钟并初始化两个 DMA 流。PA9/PA10 的 GPIO 配置在 `main.c` 的 `uart_init` 里。`rx_buffer[16]` 是文件作用域静态量，初值 0，`rx_done` 置位后才打印前两个字节。

### 关键参数与调优

- 轮询余量（最多 10 ms）大于传输时间（1.39 ms），时序测量需在回调里打时间戳而非靠轮询。
- 两个流共用通道 4 是 USART1 的 DMA 请求映射，改实例时通道号随外设变化，流号需对照数据手册。
- 无 `USART1_IRQHandler` 时 UART 错误不可见；要观测溢出与帧错误需补中断处理函数并服务错误标志。
- 接收长度固定 16 字节，`DMA_NORMAL` 一次搬完即停；复用需重新调用 `HAL_UART_Receive_DMA` 武装。

### 预期输出与故障排查

预期输出：DMA 发送 `usart-dma ready` 后，阻塞打印 `rx arm`，终端发满 16 字节后打印 `rx[0]=0xXX`、`rx[1]=0xXX` 与 `usart-dma done`，随后进入 100 ms 空闲循环。两个完成等待的轮询余量各最多 10 ms。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 完成确认明显晚于传输 | 轮询粒度 10 ms 约为传输时间 7 倍 | 在回调里打时间戳，或缩短轮询间隔 |
| 发送不足 16 字节后无反应 | `rx_done` 未置位且等待无超时 | 补齐 16 字节；生产实现需加超时退出 |
| UART 错误无任何提示 | 无 `USART1_IRQHandler` 服务错误标志 | 补中断处理函数并处理溢出与帧错误 |
| 串口无横幅 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA9 与 115200 8N1 |

构建 VERIFIED（Round 71，`arm-none-eabi-size`：text 26032，data 9，bss 1316，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证轮询粒度与无 UART 中断处理函数在真实串口下的硬件行为。

## 深度文档（Round 72）

### 原理

本页讲主机操作规程与单次事务的时序。`main` 只做一笔事务：先用 DMA 发送横幅 `usart-dma ready\n`，等 `tx_done`，再用阻塞发送打印 `rx arm`，然后以 `sizeof(rx_buffer)` 即 16 字节武装 `HAL_UART_Receive_DMA`，等 `rx_done` 后打印 `rx[0]` 与 `rx[1]`，进入 `HAL_Delay(100)` 空闲循环。主机必须在看到 `rx arm` 后发送恰好 16 字节：`rx_done` 只在 DMA 搬满 16 字节后由回调置位，发少于 16 字节时主循环在 `while (!rx_done)` 里无超时地等待；多于 16 字节时前 16 字节触发完成，其余字节不被本次接收收集。`rx_buffer` 是文件作用域静态量，初值 0，16 个字节全部收进缓冲，打印只看前 2 个。`tx_done` 与 `rx_done` 只置位、从不清零，所以程序不会第二次武装。DMA 只用于横幅发送与接收，`rx arm`、`print_hex` 与 `usart-dma done` 都走阻塞的 `HAL_UART_Transmit`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| DMA | 发送 / 接收 | DMA2 Stream7 / Stream5，通道 4，字节对齐，`DMA_NORMAL`，优先级 HIGH，FIFO 关闭 |
| 串口 | 调试输出 | 115200 8N1，无流控 |

`HAL_MspInit` 使能 GPIOA 与 DMA2 时钟，`HAL_UART_MspInit` 使能 USART1 时钟并初始化两个 DMA 流，NVIC 优先级均为 2。PA9/PA10 的 GPIO 配置在 `main.c` 的 `uart_init` 里。本文件没有 `USART1_IRQHandler`，只有 `DMA2_Stream7_IRQHandler` 与 `DMA2_Stream5_IRQHandler`，完成回调经 DMA 中断链到达。

### 关键参数与调优

- 接收长度固定 16 字节：主机规程是看到 `rx arm` 后发满 16 字节，否则程序停在等待里，生产实现需加超时。
- 只有 `rx[0]` 与 `rx[1]` 被打印：其余 14 个字节已接收但不显示，扩充打印循环即可查看全部。
- `tx_done` 与 `rx_done` 不复位：要做第二次事务需先清零两个标志，再重新武装 DMA。
- 报告全部走阻塞发送：DMA 只覆盖横幅与接收两段，串口交互的其余部分仍占用 CPU 等待发送完成。

### 预期输出与故障排查

预期输出：DMA 发送 `usart-dma ready` 后，阻塞打印 `rx arm`；终端发满 16 字节后打印 `rx[0]=0xXX`、`rx[1]=0xXX` 与 `usart-dma done`，随后进入 100 ms 空闲循环，不再接收。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 发几个字节后无任何反应 | 接收武装为 16 字节，`rx_done` 未置位且等待无超时 | 补齐 16 字节；生产实现需加超时退出 |
| 收到 16 字节后只显示两个字节 | 代码只打印 `rx[0]` 与 `rx[1]` | 扩充打印循环显示全部 16 个字节 |
| 第二次发送无响应 | 完成标志不复位，程序已进入空闲循环 | 清零 `tx_done` 与 `rx_done` 后重新武装 |
| 串口无横幅 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA9 与 115200 8N1 |

构建 VERIFIED（Round 72，`arm-none-eabi-size`：text 26032，data 9，bss 1316，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证主机 16 字节操作规程与单次事务时序在真实串口下的硬件行为。

## 深度文档（Round 73）

### 原理

本页讲横幅长度的 `sizeof - 1` 与完成回调后的阻塞发送。横幅 `usart-dma ready\n` 以 `static const char banner[]` 存放，发送长度取 `sizeof(banner) - 1U`，减 1 是为了排除字符串结尾的 `'\0'`，实际发送 16 字节，换成 `strlen` 结果相同，误用 `sizeof` 会多发一个 0x00 字节。发送与接收的报告全部走阻塞的 `HAL_UART_Transmit`，只有横幅发送与接收武装用 DMA，切换发生在完成回调之后：`HAL_UART_TxCpltCallback` 置 `tx_done`、主循环等到标志后才打印 `rx arm` 并武装接收；`HAL_UART_RxCpltCallback` 置 `rx_done` 后主循环才打印 `rx[0]` 与 `rx[1]`。`rx_buffer` 是文件作用域静态量，初值全 0，16 个字节全部收进缓冲，打印只看前 2 个，`rx[2]` 至 `rx[15]` 已接收但不显示。两个完成标志只置位、从不清零，程序只做一笔事务。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| DMA | 发送 / 接收 | DMA2 Stream7 / Stream5，通道 4，字节对齐，`DMA_NORMAL`，优先级 HIGH，FIFO 关闭 |
| 串口 | 调试输出 | 115200 8N1，无流控 |

`HAL_MspInit` 使能 GPIOA 与 DMA2 时钟，`HAL_UART_MspInit` 使能 USART1 时钟并初始化两个 DMA 流，NVIC 优先级均为 2。PA9/PA10 的 GPIO 配置在 `main.c` 的 `uart_init` 里。本文件没有 `USART1_IRQHandler`，只有 `DMA2_Stream7_IRQHandler` 与 `DMA2_Stream5_IRQHandler`，完成回调经 DMA 中断链到达。

### 关键参数与调优

- 横幅长度用 `sizeof(banner) - 1U`：改横幅文本后长度自动跟随，但必须保留减 1，否则多发终止符。
- 阻塞打印只在完成标志置位后进行：把打印提前到回调之前会与 DMA 传输重叠。
- 接收固定 16 字节、只打印前 2 个：扩充打印循环即可查看全部 16 字节，无需改 DMA 配置。
- `tx_done` 与 `rx_done` 不复位：要做第二次事务需先清零两个标志，再重新武装 DMA。

### 预期输出与故障排查

预期输出：DMA 发送 `usart-dma ready` 后，阻塞打印 `rx arm`；终端发满 16 字节后打印 `rx[0]=0xXX`、`rx[1]=0xXX` 与 `usart-dma done`，随后进入 100 ms 空闲循环，不再接收。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 横幅末尾多出一个不可见字节 | 发送长度误用 `sizeof(banner)` 未减 1 | 恢复 `sizeof(banner) - 1U` |
| 收到 16 字节后只显示两个字节 | 代码只打印 `rx[0]` 与 `rx[1]` | 扩充打印循环显示全部 16 个字节 |
| 打印与 DMA 传输重叠 | 打印被提前到完成标志置位之前 | 按 `tx_done` / `rx_done` 置位后再打印的顺序复核 |
| 第二次发送无响应 | 完成标志不复位，程序已进入空闲循环 | 清零 `tx_done` 与 `rx_done` 后重新武装 |
| 串口无横幅 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA9 与 115200 8N1 |

构建 VERIFIED（Round 73，`arm-none-eabi-size`：text 26032，data 9，bss 1316，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 `sizeof - 1` 横幅长度与完成回调后切换阻塞发送在真实串口下的硬件行为。

## 深度文档（Round 74）

### 原理

本页讲 DMA 唯一中断链与轮询标志。文件里没有 `USART1_IRQHandler`，只有 `DMA2_Stream7_IRQHandler`（发送）与 `DMA2_Stream5_IRQHandler`（接收），两者都只转发给 `HAL_DMA_IRQHandler`，完成回调经 DMA 中断链到达。`dma_tx` 与 `dma_rx` 是 `stm32f4xx_hal_msp.c` 的文件作用域静态量，均为通道 4、字节对齐、`DMA_NORMAL`、优先级 HIGH、FIFO 关闭，`HAL_UART_MspInit` 完成 `HAL_DMA_Init` 并挂到 `uart->hdmatx`/`uart->hdmarx`，NVIC 优先级均为 2。主循环靠两个 `volatile uint8_t` 标志轮询：`while (!tx_done) HAL_Delay(10)` 与 `while (!rx_done) HAL_Delay(10)`，无超时退出。横幅 `static const char banner[]` 定义在 `main` 内部，发送长度 `sizeof(banner) - 1U` 为 16 字节。`rx_buffer` 是文件作用域静态量，初值全 0。`HAL_UART_Transmit_DMA` 与 `HAL_UART_Receive_DMA` 的返回值均未检查，`print_hex` 用 `char buf[3]` 输出两位大写十六进制加换行。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| DMA | 发送 / 接收 | DMA2 Stream7 / Stream5，通道 4，字节对齐，`DMA_NORMAL`，优先级 HIGH，FIFO 关闭 |
| 串口 | 调试输出 | 115200 8N1，无流控 |

`HAL_MspInit` 使能 GPIOA 与 DMA2 时钟，`HAL_UART_MspInit` 使能 USART1 时钟并初始化两个 DMA 流。PA9/PA10 的 GPIO 配置在 `main.c` 的 `uart_init` 里。`tx_done` 与 `rx_done` 只置位、从不清零，程序只做一笔事务。

### 关键参数与调优

- 完成通知只经 DMA 中断：新增 `USART1_IRQHandler` 前先确认 HAL 的 DMA 链已覆盖发送与接收完成。
- 等待循环无超时：主机发不满 16 字节时程序永久停在 `while (!rx_done)`，生产实现需加超时。
- 两个 DMA 流共用通道 4：发送与接收分属不同 Stream，改流号时同步改中断入口与 `hdmatx`/`hdmarx`。
- `HAL_UART_Receive_DMA` 返回值未检查：武装失败时 `rx_done` 不会置位，等待循环无从区分。

### 预期输出与故障排查

预期输出：DMA 发送 `usart-dma ready` 后，阻塞打印 `rx arm`；终端发满 16 字节后打印 `rx[0]=0xXX`、`rx[1]=0xXX` 与 `usart-dma done`，随后进入 100 ms 空闲循环。横幅共 16 字节，末尾无 `0x00`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 发不满 16 字节后永久无反应 | 等待循环无超时，`rx_done` 未置位 | 补齐 16 字节；生产实现需加超时退出 |
| DMA 完成回调不触发 | 只配了 USART 中断而 DMA 流中断未使能 | 按 MSP 的 Stream5/Stream7 NVIC 配置复核 |
| 横幅末尾多出一个不可见字节 | 发送长度误用 `sizeof(banner)` 未减 1 | 恢复 `sizeof(banner) - 1U` |
| 第二次发送无响应 | 完成标志不复位，程序已进入空闲循环 | 清零 `tx_done` 与 `rx_done` 后重新武装 |
| 串口无横幅 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA9 与 115200 8N1 |

构建 VERIFIED（Round 74，`arm-none-eabi-size`：text 26032，data 9，bss 1316，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 DMA 唯一中断链与无超时轮询标志在真实串口下的硬件行为。

## 深度文档（Round 75）

### 原理

本页讲发送与接收的顺序与等待粒度。`main` 先用 `HAL_UART_Transmit_DMA` 发静态横幅 `usart-dma ready\n`，以 `HAL_Delay(10)` 轮询 `tx_done`，发送完成后才打印 `rx arm` 并用 `HAL_UART_Receive_DMA` 武装 16 字节接收，同样轮询 `rx_done`。接收完成后只打印 `rx[0]` 与 `rx[1]`，`rx_buffer` 的其余 14 字节不输出。横幅长度用 `sizeof(banner) - 1U` 排除结尾 NUL。两个等待都没有超时：对端不发数据时程序停在 `rx_done` 轮询，发送中断丢失时停在 `tx_done` 轮询。`print_hex` 把两个十六进制字符加换行直接发走。`tx_done` 与 `rx_done` 都由对应的完成回调置位，回调先核对 `uart->Instance == USART1`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld` |
| 串口 | 调试与数据 | 115200 8N1，无流控 |

`HAL_MspInit` 使能 GPIOA 与 DMA2 时钟，`HAL_UART_MspInit` 使能 USART1 时钟并把 `dma_tx`（DMA2 Stream7，通道 4）与 `dma_rx`（DMA2 Stream5，通道 4）挂到 `uart->hdmatx`/`hdmarx`，均为字节对齐、FIFO 关闭、优先级高、普通模式，NVIC 优先级 2。`DMA2_Stream7_IRQHandler` 与 `DMA2_Stream5_IRQHandler` 在 `main.c` 中，无 `USART1_IRQHandler`。

### 关键参数与调优

- 发送先于接收武装：横幅先发完再接收，避免接收缓冲在发送期间被对端数据占用。
- 接收长度 16 字节、只打印前 2 字节：协议帧超过 16 字节时接收会在帧中途完成，打印内容不完整。
- 轮询粒度 `HAL_Delay(10)`：最坏延迟约 10 ms，需要低延迟时改成事件等待或直接返回。
- 等待无超时：需要故障可见时给两个轮询加计数上限，超时后打印状态并重新武装。

### 预期输出与故障排查

预期输出：先打印 `usart-dma ready`，随后打印 `rx arm`，对端发送 16 字节后打印 `rx[0]=0xNN`、`rx[1]=0xNN` 与 `usart-dma done`，之后每 100 ms 空转。接收只发生一次。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 停在 `rx arm` 之后 | 对端未发送满 16 字节 | 发送满 16 字节，或按协议改接收长度 |
| 停在横幅之后 | 发送完成回调未触发 | 核对 DMA2 Stream7 中断使能与回调实例判断 |
| 打印的字节与发送不符 | 对端发送长度不足 16 字节 | 补齐发送长度后再核对前两字节 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA9 与 115200 8N1 |

构建 VERIFIED（Round 75，`arm-none-eabi-size`：text 26032，data 9，bss 1316，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证发送先行与接收长度在真实串口下的硬件行为。

## 深度文档（Round 76）

### 原理

本页讲 DMA 独占传输与阻塞打印的混合方式。本例没有 `USART1_IRQHandler`，串口数据只走 DMA 中断：`DMA2_Stream7_IRQHandler` 服务发送流，`DMA2_Stream5_IRQHandler` 服务接收流，两个入口都在 `main.c`，`HAL_UART_MspInit` 只负责 DMA 句柄与 NVIC（优先级 2）。`HAL_UART_TxCpltCallback` 与 `HAL_UART_RxCpltCallback` 都先核对 `uart->Instance == USART1` 再置 `tx_done`/`rx_done`，两个标志都是 `volatile uint8_t`，主循环每 10 ms 轮询一次，`tx_done`/`rx_done` 全程不复位。横幅用 `HAL_UART_Transmit_DMA` 发出后才武装 16 字节接收，接收完成只打印 `rx_buffer[0]` 与 `rx_buffer[1]`，`rx_buffer` 是未初始化的 16 字节静态数组，其余 14 字节不输出。报告用的 `uart_write` 是阻塞的 `HAL_UART_Transmit`，与 DMA 传输共用同一串口句柄：横幅发完后才打印 `rx arm`，接收完成后才打印结果，阻塞打印与 DMA 传输不会重叠。`HAL_UART_Transmit_DMA` 与 `HAL_UART_Receive_DMA` 的返回值未检查，武装失败时主循环会停在对应的轮询里。`print_hex` 直接写 3 字节（两个十六进制字符加换行），不写 NUL 终止符。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA9 | USART1 TX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| PA10 | USART1 RX | `GPIO_AF7_USART1`，推挽，高速，不上拉 |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld`（FLASH 1 MiB / RAM 128 KiB，栈 0x400） |
| 串口 | 调试与数据 | 115200 8N1，无流控 |

`HAL_MspInit` 使能 GPIOA 与 DMA2 时钟，`HAL_UART_MspInit` 使能 USART1 时钟并配置 `dma_tx`（DMA2 Stream7，通道 4）与 `dma_rx`（DMA2 Stream5，通道 4），均为字节对齐、单突发、FIFO 关闭、普通模式、优先级高；UART 引脚在 `main.c` 的 `uart_init` 中配置。两个 DMA 流共用通道 4，这是 DMA2 对 USART1 的固定映射。`CMakeLists.txt` 链接 `stm32f4xx_hal_uart.c` 与 `stm32f4xx_hal_dma.c`。

### 关键参数与调优

- 无 UART 中断入口：溢出、帧错误等 UART 状态标志没有服务路径，异常时只能靠 `rx_done` 不置位来察觉，需要错误可见时补 `USART1_IRQHandler`。
- 发送与接收标志不复位：本例只做一次收发，重复收发时先清零 `tx_done` 与 `rx_done` 再重新武装。
- 轮询粒度 `HAL_Delay(10)`：完成后的反应最坏延迟约 10 ms，需要低延迟时改成事件等待或直接返回。
- 接收长度 16 字节、只打印前 2 字节：协议帧超过 16 字节时接收会在帧中途完成，打印内容不完整；对端少发则 `rx_done` 永不置位。
- 阻塞打印与 DMA 共用句柄：`uart_write` 只在 DMA 传输完成之后调用，调用顺序不可调换，否则打印会与 DMA 传输抢占串口。

### 预期输出与故障排查

预期输出：先打印 `usart-dma ready`，随后打印 `rx arm`，对端发送 16 字节后打印 `rx[0]=0xNN`、`rx[1]=0xNN` 与 `usart-dma done`，之后每 100 ms 空转。接收只发生一次。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 停在 `rx arm` 之后 | 对端未发送满 16 字节 | 发送满 16 字节，或按协议改接收长度 |
| 停在横幅之后 | 发送完成回调未触发 | 核对 DMA2 Stream7 中断使能与回调实例判断 |
| 打印的字节与发送不符 | 对端发送长度不足 16 字节 | 补齐发送长度后再核对前两字节 |
| 第二次发送无响应 | 完成标志不复位，程序已进入空闲循环 | 清零 `tx_done` 与 `rx_done` 后重新武装 |
| 串口无横幅 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA9 与 115200 8N1 |

构建 VERIFIED（Round 76，`arm-none-eabi-size`：text 26032，data 9，bss 1316，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 DMA 独占传输与阻塞打印共用句柄在真实串口下的硬件行为。
