# spi-dma — STM32F407 SPI1 DMA transmit/receive

## 目的

Transmit and receive 4 bytes over SPI1 using DMA (TX DMA2
Stream3, RX DMA2 Stream4) and report the first received byte
over UART. Distinct from `spi` (blocking self-test) and
`spi-it` (interrupt-driven `HAL_SPI_TransmitReceive_IT`).

## 原理

PA7/PA6/PA5 are `GPIO_AF5_SPI1` (MOSI/MISO/SCK); PA4 is a
push-pull software CS. `HAL_SPI_MspInit` initializes DMA2
Stream3 (channel 3, memory-to-peripheral) and DMA2 Stream4
(channel 3, peripheral-to-memory) and links them as
`hspi->hdmatx`/`hspi->hdmarx`. `HAL_SPI_TransmitReceive_DMA`
moves `DE AD BE EF` out and captures the received bytes;
`HAL_SPI_TxRxCpltCallback` sets `spi_done`. CS is asserted
around the transfer and released after completion. Results
print over USART2 (PA2/PA3, 115200 8N1). Independent
rewrite of the local Hardware direction, ported from
bare-metal F103 thinking to F4 HAL. No external hardware is
needed.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SPI1 MOSI | PA7 | No external device needed |
| SPI1 MISO | PA6 | No external device needed |
| SPI1 SCK | PA5 | No external device needed |
| CS | PA4 | Software CS |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `spi-dma start`, then `rx[0]=0x`
plus the first received byte, then `spi-dma done`.

## 构建

```sh
cmake -S examples/stm32f4/spi-dma -B build/spi-dma \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/spi-dma
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify the
received byte on USART2 (PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 34). Hardware INCONCLUSIVE — on-board SPI
availability was not confirmed and flashing was not run.

## 深度文档（Round 46）

### 原理

`spi-dma` 用 SPI1 + DMA 做 4 字节全双工传输：软件片选 PA4
拉低后调用 `HAL_SPI_TransmitReceive_DMA`，发送由 DMA2 Stream3
（通道 3，内存→外设）搬运，接收由 DMA2 Stream4（通道 3，
外设→内存）搬运，`DMA2_Stream3_IRQHandler` / `DMA2_Stream4_IRQHandler`
把完成事件交给 `HAL_DMA_IRQHandler`，`HAL_SPI_TxRxCpltCallback`
把 `spi_done` 置 1，主循环轮询等待后拉高片选并打印 `rx[0]`。
传输期间 CPU 不参与字节搬运，与中断式 `spi-it` 的区别是
数据搬运由 DMA 完成，CPU 只处理完成事件。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| SPI1 MOSI | PA7 (`GPIO_AF5_SPI1`) | `GPIO_MODE_AF_PP` |
| SPI1 MISO | PA6 (`GPIO_AF5_SPI1`) | 同上 |
| SPI1 SCK | PA5 (`GPIO_AF5_SPI1`) | 同上 |
| CS（软件） | PA4 | `GPIO_MODE_OUTPUT_PP`，`GPIO_PULLUP`，初始高 |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | SPI 从设备 / 逻辑分析仪 | 任意响应字节即可验证收发路径 |

SPI 参数：主模式、双线、8 位、模式 0（`SPI_POLARITY_LOW` /
`SPI_PHASE_1EDGE`）、分频 16、MSB 先行、软件 NSS。DMA 在
`stm32f4xx_hal_msp.c` 配置：`DMA2_Stream3` / `DMA2_Stream4`，
通道 3，字节对齐，`DMA_NORMAL`，优先级 HIGH，FIFO 关闭，
`DMA2_Stream3_IRQn` / `DMA2_Stream4_IRQn` 均优先级 2。

### 关键参数与调优

- DMA 流与通道映射：SPI1 TX = DMA2 Stream3 ch3，RX = DMA2
  Stream4 ch3（RM0090）。换 SPI 外设时必须按参考手册重配
  流/通道，`HAL_SPI_TransmitReceive_DMA` 不会自动选择。
- `DMA_NORMAL` 模式：每次传输后 DMA 停止，需重新发起；
  连续传输场景改 `DMA_CIRCULAR` 并配合环形缓冲。
- `spi_done` 是 `volatile uint8_t`：发起传输前应清零（本例
  仅传输一次，静态初值 0 即可）；复用时漏清零会让等待
  循环立即退出。
- 等待粒度 10 ms：4 字节在约 5.25 MHz 下传输不到 10 µs，
  等待循环的实际开销远大于传输本身；实时性要求高时
  在回调里直接处理结果。
- 本例只打印 `rx[0]`：验证 DMA 收发路径是否打通；扩展时
  打印全部 `rx[0..3]` 并对比预期响应。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与 `spi-dma done`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 无 `rx[0]` | DMA 中断未触发或 `spi_done` 未置位 | 检查 DMA2 Stream3/4 IRQ |
| `rx[0]=0x00` | 从设备无响应或 MISO 悬空 | 检查 PA6 接线与从设备上电 |
| `rx[0]=0xFF` | MISO 悬空被上拉 | 确认从设备 MISO 已连接 |
| 卡在等待循环 | 传输未完成 | 检查 DMA 流/通道映射与片选时序 |
| 数据错位 | CPOL/CPHA 与从设备不匹配 | 对照器件手册改 `CLKPolarity` / `CLKPhase` |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SPI 从设备验证。

## 深度文档（Round 48）

### 原理

本页复盘 DMA 传输的完成判定路径：`HAL_SPI_TransmitReceive_DMA`
同时启动 TX 与 RX 两个 DMA 流，数据搬运由 DMA 引擎完成，
SPI 外设只负责时序。两个流各自的完成中断
（`DMA2_Stream3_IRQHandler` / `DMA2_Stream4_IRQHandler`）经
`HAL_DMA_IRQHandler` 把事件送回 HAL，HAL 在 SPI 层面确认
TX 与 RX 都完成后才调用 `HAL_SPI_TxRxCpltCallback` 置
`spi_done`。因此 `spi_done` 意味着“收发都已结束”，而非
单侧 DMA 完成——只看其中一个 DMA 流的中断标志会提前判定。
`DMA_NORMAL` 模式下每个流传输完一次即停止，第二次传输
必须重新调用 `HAL_SPI_TransmitReceive_DMA` 重新武装。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| SPI1 MOSI | PA7 (`GPIO_AF5_SPI1`) | DMA2 Stream3 ch3 内存→外设 |
| SPI1 MISO | PA6 (`GPIO_AF5_SPI1`) | DMA2 Stream4 ch3 外设→内存 |
| SPI1 SCK | PA5 (`GPIO_AF5_SPI1`) | 分频 16，模式 0 |
| CS（软件） | PA4 | `GPIO_MODE_OUTPUT_PP`，初始高 |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | SPI 从设备 / 逻辑分析仪 | 任意响应字节即可验证 |

DMA 配置（`stm32f4xx_hal_msp.c`）：字节对齐、内存自增、
外设地址固定、`DMA_NORMAL`、优先级 HIGH、FIFO 关闭、
`DMA_MBURST_SINGLE` / `DMA_PBURST_SINGLE`。

### 关键参数与调优

- FIFO 关闭与单突发：`DMA_FIFOMODE_DISABLE` 让 DMA 每个
  请求只搬一个字节，适合 8 位数据的 SPI；若改用 16 位
  数据宽度或突发传输，需同步调整 `PeriphDataAlignment`
  与突发配置。
- 优先级 HIGH：`DMA_PRIORITY_HIGH` 让 SPI 的 DMA 请求
  优先于低优先级流；多外设共用 DMA2 时应评估仲裁冲突。
- `spi_done` 的复用：本例只传输一次，静态初值 0 足够；
  循环传输时必须在每次 `HAL_SPI_TransmitReceive_DMA`
  之前清零，否则 `while (!spi_done)` 立即退出并拉高片选。
- 片选与 DMA 的先后：拉低片选在发起 DMA 之前，拉高在
  `spi_done` 之后；颠倒顺序会让从设备在数据未到齐时
  采样，或在传输中途释放片选。
- SPI 中断与 DMA 中断并存：`SPI1_IRQHandler` 处理 SPI
  控制器事件，DMA 流中断处理搬运完成；两者都使能，
  缺一不可——只使能 DMA 中断时 HAL 无法推进 SPI 状态机。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与 `spi-dma done`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 等待循环不退出 | 只有单侧 DMA 完成 | 确认 `HAL_SPI_TxRxCpltCallback` 而非 DMA 标志 |
| 第二次传输立即返回 | `spi_done` 未清零 | 每次传输前复位 `spi_done` |
| 数据只收一半 | RX 流未武装 | 检查 `HAL_SPI_TransmitReceive_DMA` 的 RX 参数 |
| 片选时序错乱 | 片选与 DMA 顺序颠倒 | 拉低在前、拉高在 `spi_done` 后 |
| DMA 中断无响应 | 流中断未使能 | 检查 DMA2 Stream3/4 IRQ |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SPI 从设备验证。

## 深度文档（Round 49）

### 原理

本页从 HAL 初始化与错误处理角度复盘：`spi_init` 先配置
PA7/PA6/PA5 为 `GPIO_AF5_SPI1`、PA4 为软件片选输出，再设置
`spi_handle` 的主模式、双线、8 位、模式 0、分频 16、MSB
先行、软件 NSS，最后 `HAL_SPI_Init`。DMA 句柄在
`HAL_SPI_MspInit` 里初始化并绑定到 `spi_handle.hdmatx` /
`hdmarx`，应用层直接调用 `HAL_SPI_TransmitReceive_DMA`。
错误处理方面：`HAL_SPI_Init` 与 `HAL_SPI_TransmitReceive_DMA`
的返回值均未检查，`spi_done` 只有成功路径置位；传输错误时
主循环会永久等待 `while (!spi_done)`。`HAL_SPI_ErrorCallback`
未重写，错误事件无法快速失败——这是本例与 `spi-it` 共有的
结构性缺口，批量传输时应在错误回调里置位标志并上报。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| SPI1 MOSI | PA7 (`GPIO_AF5_SPI1`) | DMA2 Stream3 ch3 内存→外设 |
| SPI1 MISO | PA6 (`GPIO_AF5_SPI1`) | DMA2 Stream4 ch3 外设→内存 |
| SPI1 SCK | PA5 (`GPIO_AF5_SPI1`) | 分频 16，模式 0 |
| CS（软件） | PA4 | `GPIO_MODE_OUTPUT_PP`，初始高 |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | SPI 从设备 / 逻辑分析仪 | 任意响应字节即可验证 |

初始化顺序：GPIO → `HAL_SPI_Init` → DMA 句柄绑定（MSP）
→ 中断使能。`HAL_NVIC_SetPriority(SPI1_IRQn, 2U, 0U)` 与
DMA 流中断优先级均为 2。

### 关键参数与调优

- 初始化返回值未检查：`HAL_SPI_Init` 失败时 `spi_handle`
  状态未知，`HAL_SPI_TransmitReceive_DMA` 会返回错误但
  `spi_done` 不置位，主循环永久等待。生产实现应在
  `HAL_SPI_Init` 后检查返回值并打印错误。
- `HAL_SPI_ErrorCallback` 缺失：SPI 溢出、模式错误等事件
  只会让 DMA 停止，`spi_done` 保持 0。重写错误回调置位
  `spi_done` 并记录错误码是快速失败的最小改动。
- `spi_done` 的 `volatile` 语义：中断回调写、主循环读，
  `volatile` 防止编译器把等待循环优化成死循环；静态初值
  0 适合一次性传输，循环传输时必须每次清零。
- 等待粒度 10 ms：4 字节传输不到 10 µs，等待循环的实际
  开销远大于传输本身；实时性要求高时在回调里直接处理
  结果，避免轮询延迟。
- 分频 16 的时钟预算：APB2 84 MHz / 16 ≈ 5.25 MHz，
  对多数传感器足够；高速 Flash 读出时应改分频 2–4 并
  确认从设备时序裕量。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与 `spi-dma done`。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 永久等待 `spi_done` | 初始化失败或传输错误 | 检查 `HAL_SPI_Init` 返回值，重写错误回调 |
| 等待立即退出 | `spi_done` 未清零 | 每次传输前复位 `spi_done` |
| `rx[0]=0x00` | 从设备无响应或 MISO 悬空 | 检查 PA6 接线与从设备上电 |
| 数据错位 | CPOL/CPHA 与从设备不匹配 | 对照器件手册改 `CLKPolarity` / `CLKPhase` |
| DMA 中断无响应 | 流中断未使能 | 检查 DMA2 Stream3/4 IRQ |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SPI 从设备验证。

## 深度文档（Round 50）

本页复盘 DMA 缓冲区的生命周期与内存模型：`tx[4]` 与
`rx[4]` 是 `main` 栈上的局部数组，DMA 直接读写它们的
地址，CPU 在传输期间只等待 `spi_done`。

### 原理

`main` 先把 `tx` 初始化为 `{0xDE, 0xAD, 0xBE, 0xEF}`、
`rx` 清零，把 PA4 拉低选中从设备，再调用
`HAL_SPI_TransmitReceive_DMA(&spi_handle, tx, rx, 4U)`。
返回后 DMA2 Stream3（通道 3，`DMA_MEMORY_TO_PERIPH`）
从 `tx` 读出，DMA2 Stream4（通道 3，
`DMA_PERIPH_TO_MEMORY`）写入 `rx`。两个流的 `MemInc`
使能、`PeriphInc` 关闭，字节对齐，`Mode` 为
`DMA_NORMAL`。主循环以 `HAL_Delay(10)` 轮询
`spi_done`，收发都完成后才置 1；CS 随后释放。

缓冲区的存活靠 `main` 的栈帧：等待循环在 `main` 内，
`tx` 与 `rx` 的栈槽不会被回收。如果把传输移进返回
后才打印的函数，或在传输期间修改 `tx`，DMA 会读到
被改写的字节；`spi_done` 置位前读 `rx` 也可能拿到
未写完的数据。`DMA_NORMAL` 是单次模式，流跑完即停，
第二次传输必须重新调用 `HAL_SPI_TransmitReceive_DMA`
重新武装，并先清零 `spi_done`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 | SPI1 MOSI | AF5_SPI1，推挽，高速 |
| PA6 | SPI1 MISO | AF5_SPI1，推挽，高速 |
| PA5 | SPI1 SCK | AF5_SPI1，推挽，高速 |
| PA4 | 片选 CS | 软件控制，推挽，上拉，空闲高电平 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| DMA2 Stream3 / 4 | SPI1 TX / RX | 通道 3，内存到外设 / 外设到内存 |

### 关键参数与调优

- 缓冲区寿命规则：DMA 启动后到 `spi_done` 置位前，
  `tx` 只读、`rx` 只由 DMA 写；改用回调处理时
  也要在 `spi_done` 之后访问 `rx`。
- CS 时序由软件决定：`SPI_NSS_SOFT` 下 PA4 的
  拉低必须早于 DMA 调用，释放必须晚于 `spi_done`。
- 等待粒度为 10 ms，远大于 4 字节的实际传输
  时间。轮询只决定何时释放 CS 与打印；扩大
  传输时只需改 `tx` / `rx` 大小与长度实参。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与
`spi-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `rx` 全为 `0x00` | DMA 尚未写完就读取，或 MISO 无信号 | 等 `spi_done` 后再读 `rx`，检查 PA6 接线 |
| `rx` 字节错位或半新半旧 | 传输期间修改了 `tx` 或提前读 `rx` | 传输期间冻结 `tx`，`spi_done` 后再访问 `rx` |
| CS 提前释放后从设备无响应 | CS 释放早于 DMA 完成 | 把 PA4 置高移到 `spi_done` 轮询之后 |
| 第二次传输无数据 | `DMA_NORMAL` 未重新武装或 `spi_done` 未清零 | 每次传输前清零 `spi_done` 并重新调用 DMA 接口 |
| 永久等待 `spi_done` | 传输错误无错误回调兜底 | 增加 `HAL_SPI_ErrorCallback` 置位 `spi_done` |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SPI 从设备验证 DMA 缓冲区生命周期。

## 深度文档（Round 51）

本页复盘中断优先级与 DMA 仲裁：三个中断同为优先级 2，
DMA 完成路径与 SPI1 中断分工不同，SysTick 优先级最低。

### 原理

`HAL_SPI_MspInit` 把 DMA2 Stream3（通道 3，
`DMA_MEMORY_TO_PERIPH`）与 DMA2 Stream4（通道 3，
`DMA_PERIPH_TO_MEMORY`）都设为 `DMA_PRIORITY_HIGH`、
`DMA_NORMAL`，并对三个 IRQ 全部调用
`HAL_NVIC_SetPriority(..., 2U, 0U)`。抢占与子优先级
完全相同，代码没有区分，同优先级时由 NVIC 按向量号
裁决；两个 DMA 流同为 `DMA_PRIORITY_HIGH`，全双工时
SPI 同时请求收发两路，DMA2 仲裁器按硬件规则服务。
实际只有 4 字节，仲裁差异在当前规模下不可见。

`SPI1_IRQHandler` 只调用 `HAL_SPI_IRQHandler`；两个
DMA 处理函数分别调用 `HAL_DMA_IRQHandler(spi_handle.hdmatx)`
与 `HAL_DMA_IRQHandler(spi_handle.hdmarx)`。`spi_done`
只在 `HAL_SPI_TxRxCpltCallback` 里置位，即 DMA 完成
路径触发回调，SPI1 中断本身不置完成标志，DMA 模式下
主要承担错误处理。本例没有 USART2 中断：`uart_init`
未使能 `USART2_IRQn`，文件里也没有 `USART2_IRQHandler`。
`uart_write` 与 `print_hex` 用 `HAL_UART_Transmit(..., HAL_MAX_DELAY)`
阻塞发送，只在传输启动前与 `spi_done` 轮询之后调用。
共享的 `stm32f4xx_hal_conf.h` 里 `TICK_INT_PRIORITY`
为 `0x0F`，数值越大优先级越低，优先级 2 的中断会抢占
SysTick；抢占只拉长 `uwTick` 推进，`HAL_Delay(10)`
轮询仍能工作。`DMA_NORMAL` 传输完即停，第二次传输
须重新调用 `HAL_SPI_TransmitReceive_DMA` 并先清零 `spi_done`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 / PA6 / PA5 | SPI1 MOSI / MISO / SCK | AF5_SPI1，推挽，高速 |
| PA4 | 片选 CS | 软件控制，推挽，上拉，空闲高电平 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1，阻塞收发 |
| DMA2 Stream3 / 4 | SPI1 TX / RX | 通道 3，优先级均为 2 |
| SPI1_IRQn | SPI1 中断 | 优先级 2，子优先级 0 |

### 关键参数与调优

- 三个中断同为优先级 2：改其中一个会改变错误处理与
  完成回调的相对时序，需要连带复核 `spi_done` 的置位路径。
- 预分频 `SPI_BAUDRATEPRESCALER_16`，84 MHz 下约 5.25 MHz，
  4 字节约 6 µs，远小于 10 ms 轮询粒度。
- 两个 DMA 流同为 `DMA_PRIORITY_HIGH`，字节对齐、`MemInc`
  使能、`PeriphInc` 关闭；FIFO 关闭时每字节都经 DMA 请求。
- `spi_done` 为 `volatile uint8_t`，只置位一次，`main` 只做
  一次传输。复用时每次传输前必须清零。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与 `spi-dma done`；
`rx[0]` 的值取决于从设备应答。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 永久等待 `spi_done` | DMA 流中断未使能或 `hdmatx` / `hdmarx` 绑定错误 | 检查两个 Stream 的 IRQ 使能与 MSP 绑定 |
| 传输完成但无 `rx` 数据 | 把 SPI1 中断路径当作完成判定 | 确认 `spi_done` 只由 `HAL_SPI_TxRxCpltCallback` 置位 |
| `HAL_Delay` 看似停滞 | 优先级 2 中断抢占 SysTick，延时被拉长 | 区分抢占拉长与真正卡死，检查中断是否返回 |
| 第二次传输无响应 | `DMA_NORMAL` 未重新武装或 `spi_done` 未清零 | 每次传输前清零标志并重新调用 DMA 接口 |
| 打印与传输数据冲突 | 误以为 UART 有中断保护 | 本例 UART 为阻塞发送，只在传输前后调用 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SPI 从设备验证三中断同优先级下的仲裁与 SysTick 抢占。

## 深度文档（Round 52）

### 原理

本页讲 CS 协议与帧定界。`spi_init` 把 PA4
配成推挽输出、上拉、初始高电平，`spi_handle.Init.NSS`
为 `SPI_NSS_SOFT`，硬件 NSS 引脚不参与片选，CS 完全由
软件 GPIO 控制。`main` 先 `HAL_GPIO_WritePin(GPIOA,
GPIO_PIN_4, GPIO_PIN_RESET)` 拉低 CS，再调用
`HAL_SPI_TransmitReceive_DMA(..., 4U)`；只有
`while (!spi_done)` 退出后才拉高 CS。CS 窗口因此严格
包住整个 DMA 传输，`spi_done` 由
`HAL_SPI_TxRxCpltCallback` 置位，中途不抬 CS。

全双工是接收成立的前提。`SPI_DIRECTION_2LINES` 下
`HAL_SPI_TransmitReceive_DMA` 以 `tx` 数组驱动时钟，
MISO 在同一时钟沿同步移入 `rx`，收发同时进行。只发不
收的 `Transmit` 不产生 `rx` 数据；`rx` 初值全 0 只是
占位，值只在 4 个时钟周期全部走完后才有效。

4 字节 `{0xDE, 0xAD, 0xBE, 0xEF}` 是测试图案，不是
命令。代码没有地址字节、读/写位或长度字段，从设备
只看到 CS 拉低期间的 4 个时钟。真实外设通常先接收
一个地址字节，最高位为读/写位，低 7 位为地址，后续
字节才是数据；把 `0xDE` 直接发给这类器件会被当作
读地址 `0x6F` 的指令。`SPI_POLARITY_LOW` 加
`SPI_PHASE_1EDGE` 为模式 0，`SPI_FIRSTBIT_MSB`，
`CRCCalculation` 关闭，无校验帧尾。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 / PA6 / PA5 | SPI1 MOSI / MISO / SCK | AF5_SPI1，推挽，高速 |
| PA4 | 软件 CS | 推挽，上拉，空闲高电平 |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| DMA2 Stream3 | SPI1 TX | 通道 3，内存到外设 |
| DMA2 Stream4 | SPI1 RX | 通道 3，外设到内存 |

### 关键参数与调优

- CS 拉低在 DMA 启动之前，拉高在 `spi_done` 之后。
  颠倒顺序会让从设备在首字节或末字节时失去片选。
- 帧长固定为 4 字节。换真实器件时先按其协议拆出
  地址字节与数据字节，再决定 `tx` / `rx` 长度。
- 预分频 `SPI_BAUDRATEPRESCALER_16`，84 MHz 下约
  5.25 MHz。慢速器件先降预分频，再确认 CS 建立时间。
- `spi_done` 只在回调中置位且从不清零。本例单次
  传输；复用时每次传输前清零，并确认 CS 已回高。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与
`spi-dma done`；`rx[0]` 取决于从设备在首个时钟
返回的值。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 永久等待 `spi_done`，CS 保持低电平 | DMA 完成回调未触发 | 检查 Stream3 / Stream4 中断与 `hdmatx` / `hdmarx` 绑定 |
| `rx` 全为 `0x00` | 从设备未被选中或 MISO 未接 | 确认 PA4 拉低期间从设备使能，检查 PA6 接线 |
| 首字节错位一拍 | 把图案当命令发送，器件在等地址字节 | 按器件协议先发地址字节，再发数据 |
| 收到数据但 CS 提前抬起 | 拉高 CS 的位置早于 `spi_done` 检查 | 保持拉高在 `while (!spi_done)` 之后 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SPI 从设备验证软件 CS 窗口、全双工回读与地址字节首发行为。

## 深度文档（Round 53）

### 原理

本页讲时钟边沿与采样时刻。`spi_init` 设置
`SPI_POLARITY_LOW` 与 `SPI_PHASE_1EDGE`，即模式 0：
SCK 空闲为低电平，主机在第一个上升沿采样。
`SPI_PHASE_1EDGE` 的含义是数据在第一个时钟边沿
被采样，而非第二个边沿；CPHA=0 要求从设备在
第一个时钟到来之前就把数据放到 MOSI / MISO 上，
主机上升沿到来时直接取走当前位。SCK 回到空闲低
电平后，从设备才换上下一位。`SPI_FIRSTBIT_MSB`
使每个字节先发最高位，`tx` 的 `0xDE` 以 `1` 开头。

模式 3 与模式 0 的差别在两个位上：模式 3 为
`SPI_POLARITY_HIGH` 加 `SPI_PHASE_2EDGE`，SCK
空闲为高电平，采样发生在第二个边沿（下降沿），
数据在第一个边沿之后才更新。若从设备期望
CPHA=1，它在第一个边沿输出数据、在第二个边沿
采样；本例主机的采样沿与从设备的输出沿重合，
主机在数据换位的那一刻采样，读到的往往是上一
拍的值，整帧相对发送移位一拍，`rx` 整体错位。
同理，空闲极性不同会让从设备把 SCK 的空闲电平
误读为起始边沿。预分频 `SPI_BAUDRATEPRESCALER_16`
把 APB2 的 84 MHz 分成约 5.25 MHz，SCK 半周期
约 95 ns，数据必须在该窗口内稳定。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 / PA6 / PA5 | SPI1 MOSI / MISO / SCK | AF5_SPI1，推挽，高速 |
| PA4 | 软件 CS | 推挽，上拉，空闲高电平，`SPI_NSS_SOFT` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| DMA2 Stream3 | SPI1 TX | 通道 3，内存到外设，字节对齐 |
| DMA2 Stream4 | SPI1 RX | 通道 3，外设到内存，字节对齐 |

### 关键参数与调优

- `SPI_POLARITY_LOW` 与 `SPI_PHASE_1EDGE` 必须与
  从设备模式 0 匹配。改从设备模式时同时改极性与
  相位，单改一个会让采样沿与数据更新沿重合。
- 预分频只能取 2 的幂。84 MHz 下 16 对应约
  5.25 MHz，8 对应约 10.5 MHz；先按从设备上限
  选分频，再用示波器确认 SCK 占空比。
- `SPI_FIRSTBIT_MSB` 与从设备位序一致时，
  `0xDE` 首位为 `1`。若从设备按 LSB 优先，
  收到的是位反序的字节。
- 两路 DMA 均为 `DMA_NORMAL`、`MemInc` 使能、
  `PeriphInc` 禁用，`Priority` 为 `DMA_PRIORITY_HIGH`。
  传输长度固定 4 字节，换帧长时同步改
  `HAL_SPI_TransmitReceive_DMA` 的长度参数。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与
`spi-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `rx` 整体移位一拍 | 从设备期望 CPHA=1，采样沿与输出沿重合 | 把从设备切到模式 0，或主机改 `SPI_PHASE_2EDGE` 并同步极性 |
| `rx` 首位恒为上一拍值 | 数据在第一个边沿才更新，CPHA=0 要求首时钟前已稳定 | 确认从设备在 CS 拉低后立即输出首位 |
| SCK 空闲电平与从设备预期相反 | `SPI_POLARITY_LOW` 与从设备模式 3 空闲高电平冲突 | 按从设备模式同时设置极性与相位 |
| 字节位序颠倒 | `SPI_FIRSTBIT_MSB` 与从设备 LSB 优先不符 | 改 `SPI_FIRSTBIT_LSB` 或在从设备侧换序 |

硬件行为 INCONCLUSIVE：未烧录、未用示波器验证 SCK 空闲低电平、首上升沿采样与 5.25 MHz 时钟波形。

## 深度文档（Round 54）

### 原理

本页讲 DMA 突发与 FIFO 设置。`stm32f4xx_hal_msp.c`
中 `dma_tx` 与 `dma_rx` 均为 `DMA_FIFOMODE_DISABLE`，
且 `DMA_MBURST_SINGLE` 与 `DMA_PBURST_SINGLE`。
单突发表示每次 DMA 请求只搬一个数据项，不向 FIFO
预取多项；FIFO 关闭后 `DMA_FIFO_THRESHOLD_FULL`
没有作用，阈值设置只是未生效的残留配置。两路的
对齐均为字节：`DMA_PDATAALIGN_BYTE` 与
`DMA_MDATAALIGN_BYTE`，与 `SPI_DATASIZE_8BIT`
和 4 字节 `tx` / `rx` 数组一一对应。

`MemInc` 使能让 DMA 每搬一个字节就推进内存地址，
走完整个数组；`PeriphInc` 禁用让外设地址固定在
SPI 数据寄存器上。方向相反的两路共用同一组增量
设置，差别只在 `DMA_MEMORY_TO_PERIPH` 与
`DMA_PERIPH_TO_MEMORY`。模式为 `DMA_NORMAL`，
一次 `HAL_SPI_TransmitReceive_DMA` 搬满 4 字节后
停止，`HAL_SPI_TxRxCpltCallback` 置 `spi_done`。
优先级为 `DMA_PRIORITY_HIGH`，中断优先级均为 2。

若启用 FIFO，单突发仍只产生单项请求，FIFO 退化
为单项暂存，几乎得不到平滑收益；要让 FIFO 起作用
须把突发改成多项（如 `DMA_MBURST_INCR4`），并让
阈值与突发长度配合，否则阈值设为 `FULL` 时 DMA
要等 FIFO 攒满才搬运，小帧会长时间停滞。改 16 位
数据时只改 `SPI_DATASIZE_8BIT` 不够：对齐须改为
半字，单突发每次搬 2 字节，长度参数按 16 位项计数，
4 字节帧对应长度 2。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 / PA6 / PA5 | SPI1 MOSI / MISO / SCK | AF5_SPI1，推挽，高速 |
| PA4 | 软件 CS | 推挽，上拉，空闲高电平，`SPI_NSS_SOFT` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| DMA2 Stream3 | SPI1 TX | 通道 3，内存到外设，单突发，FIFO 禁用 |
| DMA2 Stream4 | SPI1 RX | 通道 3，外设到内存，单突发，FIFO 禁用 |

### 关键参数与调优

- 字节对齐与 8 位数据、单突发与 4 字节帧互相
  匹配。换 16 位数据时对齐、突发单位与长度计数
  须一起改，只改 `DataSize` 会让 DMA 按错步长搬运。
- 启用 FIFO 前先改突发为多项，再按突发长度设
  阈值。保持 `FULL` 阈值加多项突发时，小于阈值的
  剩余数据可能要等下一次请求才被搬走。
- `MemInc` 禁用会让每个字节都写进内存同一地址；
  `PeriphInc` 使能会让外设地址漂移，脱离 SPI
  数据寄存器。两项增量设置不要对调。
- `DMA_NORMAL` 是一次性传输。连续帧场景改循环
  模式前，先确认 `spi_done` 的消费方式与回调重入。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与
`spi-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 只有 `rx[0]` 有值，其余为 0 | `MemInc` 被禁用，DMA 反复写同一内存地址 | 恢复 `DMA_MINC_ENABLE` |
| `spi_done` 长时间不置位 | 突发与对齐不匹配，DMA 请求未被 SPI 接受 | 核对 8 位数据下字节对齐与单突发 |
| 启用 FIFO 后 4 字节传输停滞 | 阈值 `FULL` 要求攒满 FIFO，单突发凑不满 | 改多项突发并下调阈值，或保持 FIFO 禁用 |
| 16 位模式下数据错位半个字节 | 对齐仍为字节，长度按字节计数 | 改半字对齐，长度按 16 位项计算 |

硬件行为 INCONCLUSIVE：未烧录、未验证 FIFO 禁用与单突发下 4 字节 DMA 搬运、启用 FIFO 或改 16 位对齐后的硬件行为。

## 深度文档（Round 55）

### 原理

本页讲 `spi_init` 的 GPIO 初始化顺序与 CS
默认电平。`spi_init` 先用同一份
`GPIO_InitTypeDef gpio` 配置 PA7、PA6、PA5：
`GPIO_MODE_AF_PP`、`GPIO_NOPULL`、
`GPIO_SPEED_FREQ_HIGH`、`GPIO_AF5_SPI1`，
逐个 `HAL_GPIO_Init(GPIOA, &gpio)`。随后把
同一结构改成 PA4：`GPIO_MODE_OUTPUT_PP`、
`GPIO_PULLUP`、`GPIO_SPEED_FREQ_HIGH`，
初始化后立即 `HAL_GPIO_WritePin(GPIOA,
GPIO_PIN_4, GPIO_PIN_SET)`。`HAL_GPIO_Init`
只写模式与上下拉寄存器，不保证输出数据
寄存器的电平，复位后的 ODR 默认低电平。
`WritePin` 的 `SET` 补上这一缺口，让 CS
在 `HAL_SPI_Init` 完成之前就进入未选中
状态。`spi_handle.Init.NSS` 为
`SPI_NSS_SOFT`，硬件 NSS 不驱动 PA4，
CS 的每一次拉低与释放都由软件决定。

`main` 的顺序是 `HAL_Init`、`uart_init`、
`spi_init`。诊断通道先于 SPI 与 DMA 的
MSP 初始化就绪。首次传输时 `main` 先
拉低 PA4，再调 `HAL_SPI_TransmitReceive_DMA`，
轮询 `spi_done` 后释放 CS。初始化阶段的
高电平覆盖配置完成到首次拉低的整个
空闲窗口。PA4 若停在输入模式且无上拉，
电平由漏电与干扰决定，从机可能把随机
低电平当作选中信号。输出模式下的
`GPIO_PULLUP` 不驱动高电平，真正建立
默认高电平的是 `WritePin` 的 `SET`。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 / PA6 / PA5 | SPI1 MOSI / MISO / SCK | AF5_SPI1，推挽，高速，先初始化 |
| PA4 | 软件 CS | 输出推挽，上拉，初始化后 `WritePin` 置高，`SPI_NSS_SOFT` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1，`uart_init` 先于 `spi_init` |
| DMA2 Stream3 | SPI1 TX | 通道 3，内存到外设，`HAL_SPI_MspInit` 配置 |
| DMA2 Stream4 | SPI1 RX | 通道 3，外设到内存，`HAL_SPI_MspInit` 配置 |

### 关键参数与调优

- 保持 AF 三线先于 CS 的顺序，并保持
  `HAL_GPIO_Init` 之后紧跟 `WritePin` 的
  `SET`。把 `SET` 推迟到 `HAL_SPI_Init`
  之后，CS 高电平的建立窗口会向后移动。
- `SPI_NSS_SOFT` 与 PA4 软件 CS 是一对。
  改回硬件 NSS 后 PA4 的手动 `RESET` /
  `SET` 失去作用，CS 改由外设 NSS 信号
  驱动，初始化顺序须随之重写。
- `GPIO_SPEED_FREQ_HIGH` 同时用于 AF 线
  与 CS 输出。降档前先确认从机对 SCK
  边沿的采样裕量，CS 降档会拉长电平
  翻转时间。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后
`rx[0]=0x..` 与 `spi-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 初始化后从机即被选中 | `WritePin` 的 `SET` 缺失，ODR 默认低电平 | 在 PA4 初始化后立即置高 |
| CS 电平随机，读数不稳定 | PA4 停在输入模式且无上拉，电平悬空 | 配置为输出推挽并保持上拉与置高 |
| 首次传输前从机已有响应 | CS 高电平建立晚于 SPI 初始化完成 | 把 `SET` 放在 GPIO 初始化阶段 |
| SCK 边沿毛刺，从机漏采样 | SPI 引脚速度档位被降为低速 | 恢复 `GPIO_SPEED_FREQ_HIGH` |

硬件行为 INCONCLUSIVE：未烧录、未验证 AF 先于 CS 初始化与 `WritePin` 置高建立默认高电平、PA4 悬空时从机误选中的硬件行为。

## 深度文档（Round 56）

### 原理

本页讲一次 DMA 全双工传输的生命周期
与重武装。`spi_done` 是文件作用域的
`static volatile uint8_t`，静态存储
初始化为 0。`main` 先把 PA4 拉低，
再调 `HAL_SPI_TransmitReceive_DMA`
发送 `tx` 的 4 字节 `DE AD BE EF` 并
接收到 `rx[4]`。该调用只启动 DMA
并立即返回，CPU 不等待；`main` 进入
`while (!spi_done) { HAL_Delay(10); }`
轮询。DMA2 Stream3（TX）与 Stream4
（RX）均为 `DMA_NORMAL`，搬完 4 字节
后停止，`HAL_SPI_TxRxCpltCallback` 在
`Instance == SPI1` 时把 `spi_done`
置为 `1U`，轮询随之退出，PA4 才被
`WritePin` 拉高释放 CS。`main` 随后
只打印 `rx[0]`，再进入 `HAL_Delay(100)`
空闲循环。本例只做一次传输，标志
从不复位。

第二次传输必须先把 `spi_done` 清回
0，再重新拉低 PA4 并调用
`HAL_SPI_TransmitReceive_DMA`。若标志
仍为 1，轮询立即通过，CS 在 DMA
启动后即被释放，`rx` 也可能还没被
DMA 写完就被打印。`DMA_NORMAL` 的
停止点由本次调用传入的长度决定，
长度改动后 TX 与 RX 的停止位置随
之改变，CS 的释放仍只能放在完成
回调置位之后。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 / PA6 / PA5 | SPI1 MOSI / MISO / SCK | AF5_SPI1，推挽，高速，`SPI_BAUDRATEPRESCALER_16` |
| PA4 | 软件 CS | 输出推挽，上拉，传输前 `RESET`，完成轮询后 `SET` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1，阻塞打印 `rx[0]` |
| DMA2 Stream3 | SPI1 TX | 通道 3，内存到外设，`DMA_NORMAL`，`HAL_SPI_MspInit` 配置 |
| DMA2 Stream4 | SPI1 RX | 通道 3，外设到内存，`DMA_NORMAL`，`HAL_SPI_MspInit` 配置 |

### 关键参数与调优

- 保持 `spi_done` 的清零在拉低 CS 与
  调用 `HAL_SPI_TransmitReceive_DMA`
  之前。清零时机晚于调用会把本次
  传输的完成事件误判为上一次的残留。
- 轮询步长固定为 `HAL_Delay(10)`。
  4 字节传输本身远小于 10 ms，观测
  到的等待由轮询粒度决定；缩短步长
  只减少响应延迟，不改变传输长度。
- `rx` 数组声明为 4 个元素且清零，
  但 `main` 只打印 `rx[0]`。需要核对
  其余字节时，补打印 `rx[1]` 至
  `rx[3]`，不要假设它们未被 DMA 写入。
- 两路 DMA 均为 `DMA_NORMAL` 且
  优先级 `DMA_PRIORITY_HIGH`。改成
  循环模式后停止条件不再由长度决定，
  CS 释放与 `spi_done` 的语义要重写。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后
`rx[0]=0x..` 与 `spi-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 永久停在 `while (!spi_done)` | 完成回调未触发，DMA 中断或 `Instance` 守卫未匹配 | 核对 Stream3 / Stream4 中断与 `SPI1` 守卫 |
| 第二次传输 `rx` 全为旧值 | `spi_done` 未清零，轮询立即通过，CS 提前释放 | 再次传输前先把 `spi_done` 置 0 |
| CS 在数据传完前抬高 | `WritePin` 的 `SET` 放在轮询之前 | 把释放移到 `while (!spi_done)` 之后 |
| 只看到 `rx[0]`，其余字节未知 | `main` 只打印第一个接收字节 | 补打印 `rx[1]` 至 `rx[3]` 再判断收发是否完整 |

硬件行为 INCONCLUSIVE：未烧录、未验证 `HAL_SPI_TransmitReceive_DMA` 立即返回后 `spi_done` 轮询等待、CS 仅在完成回调后释放、第二次传输不清零标志时提前释放的硬件行为。

## 深度文档（Round 58）

### 原理

本页讲 `main` 里一次传输的数组初值与打印范围。`tx` 与 `rx`都是 `main`内的局部数组，
`uint8_t tx[4] = {0xDE, 0xAD, 0xBE, 0xEF}`，`uint8_t rx[4] = {0, 0, 0, 0}`。发送数据在声明时写死，接收缓冲先清零
，DMA随后逐字节覆盖。调用`HAL_SPI_TransmitReceive_DMA`的第三个参数是长度`4U`，TX与 RX的字节数由同一长度决定，
`rx[4]` 恰好收满。

启动顺序先于 CS：`uart_init` 与 `spi_init`之后先打印`uart_write("spi-dma start\n")`，再声明 `tx` 与`rx`，再把
PA4拉低，最后才启动 DMA。轮询`while (!spi_done)` 通过后才把 PA4 拉高，之后只打印`rx[0]`，再打印`spi-dma done`，
最后进入 `HAL_Delay(100)`的空闲循环。`spi_done`是文件作用域的`static volatile uint8_t`，本例只传一次，从不复位
。

`print_hex`把一个字节拆成高四位与低四位，用大写十六进制表`0123456789ABCDEF`取两个字符，第三个字节是换行，共发
3 字节。`main` 只在`rx[0]` 前加`rx[0]=0x` 前缀，`rx[1]` 至 `rx[3]` 虽然已被DMA写入却从未打印。完整转储应按
`i = 0` 至`3` 逐个打印`rx[i]=0x` 加`print_hex(rx[i])`，每行一个字节。

SPI 配置为 `SPI_FIRSTBIT_MSB`，8位数据，`SPI_POLARITY_LOW`，`SPI_PHASE_1EDGE`，分频`SPI_BAUDRATEPRESCALER_16`
，主模式双线，软件片选，CRC关闭。MSB 优先意味着 `0xDE` 先发高位`D`，再发低位 `E`；DMA按字节搬运，
字节内部位序由 SPI 外设决定。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 | SPI1 MOSI | AF5_SPI1，推挽，高速 |
| PA6 | SPI1 MISO | AF5_SPI1，推挽，高速 |
| PA5 | SPI1 SCK | AF5_SPI1，推挽，高速 |
| PA4 | 软件 CS | 输出推挽，上拉，初始 `SET`，传输前 `RESET` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| DMA2 Stream3 | SPI1 TX | 通道 3，内存到外设，字节对齐 |
| DMA2 Stream4 | SPI1 RX | 通道 3，外设到内存，字节对齐 |

### 关键参数与调优

- `rx` 的清零是初值，不是完成判定。DMA未写入时 `rx[0]`打印`00`，与从设备返回的真实 `00` 无法区分。
- 打印范围只覆盖`rx[0]`。要核对全双工是否完整，必须补打`rx[1]` 至`rx[3]`，再与期望的回显比较。
- 横幅在拉低 CS 之前发出，串口观察者能先看到 `spi-dma start`再看到接收结果。
- 两路 DMA 均为`DMA_NORMAL`、字节对齐、`MemInc` 使能、`PeriphInc`禁用、优先级 `DMA_PRIORITY_HIGH`。
- 轮询步长为`HAL_Delay(10)`。4 字节传输的等待主要由这10 ms粒度决定。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与`spi-dma done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `rx[0]=0x00` 且其余未知 | `rx` 初值清零，DMA 未写入或返回值为 0 | 补打 `rx[1]` 至 `rx[3]`，确认 DMA 是否写入 |
| 只看到一个接收字节 | `main` 只打印 `rx[0]`，其余字节未打印 | 按 `i = 0` 至 `3` 循环打印全部 `rx` |
| 串口先出现接收行 | 横幅打印位置移到拉低 CS 之后 | 把 `spi-dma start` 放回启动 DMA 之前 |
| 字节顺序颠倒 | `SPI_FIRSTBIT_MSB` 被改成 LSB 优先 | 恢复 `SPI_FIRSTBIT_MSB` 再看位序 |

硬件行为 INCONCLUSIVE：未烧录、未验证 `tx` 的 `DE AD BE EF` 按 MSB优先经DMA2 Stream3 发出、`rx[4]`的清零初值与
DMA 写入覆盖情况、以及只打印`rx[0]` 时其余三个接收字节的硬件行为。

## 深度文档（Round 60）

### 原理

本页讲完成标志的单次性与未检查的返回值。`spi_done` 是文件作用域的
`static volatile uint8_t`，初值 0，只在 `HAL_SPI_TxRxCpltCallback` 里当
`spi->Instance == SPI1` 时置 `1U`。`main` 拉低 PA4 后调
`HAL_SPI_TransmitReceive_DMA(&spi_handle, tx, rx, 4U)`，随后 `while (!spi_done)`
每次 `HAL_Delay(10)` 轮询；置位后拉高 PA4，只打印 `rx[0]`，再打印
`spi-dma done`，最后进入 `HAL_Delay(100)` 的空闲循环。标志从不复位，
本例只传一次，代码里没有任何重新武装的路径。

两个中断入口把硬件中断分发到 HAL：`SPI1_IRQHandler` 调
`HAL_SPI_IRQHandler`，`DMA2_Stream3_IRQHandler` 调 `HAL_DMA_IRQHandler(spi_handle.hdmatx)`，
`DMA2_Stream4_IRQHandler` 调 `HAL_DMA_IRQHandler(spi_handle.hdmarx)`。
`HAL_SPI_TransmitReceive_DMA` 与 `HAL_SPI_Init` 的返回值都没有被检查，
`HAL_SPI_TxRxCpltCallback` 也没有配套的错误回调。`spi_init` 先把 PA4
配成输出推挽上拉并置 `SET`，`main` 传输前再 `RESET`、完成后 `SET`；
`SPI_NSS_SOFT` 表示片选由 GPIO 手动控制，`SPI1` 本身不驱动 NSS。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 | SPI1 MOSI | AF5_SPI1，推挽，高速 |
| PA6 | SPI1 MISO | AF5_SPI1，推挽，高速 |
| PA5 | SPI1 SCK | AF5_SPI1，推挽，高速 |
| PA4 | 软件 CS | 输出推挽，上拉，初始 `SET`，传输前 `RESET` |
| PA2 / PA3 | USART2 TX / RX | AF7_USART2，115200 8N1 |
| DMA2 Stream3 | SPI1 TX | 通道 3，内存到外设，字节对齐，优先级 2 |
| DMA2 Stream4 | SPI1 RX | 通道 3，外设到内存，字节对齐，优先级 2 |
| SPI1 IRQ | SPI 完成 | `SPI1_IRQn`，优先级 2 |

### 关键参数与调优

- `tx` 为 `{0xDE, 0xAD, 0xBE, 0xEF}`，`rx` 初值全 0，长度 `4U`；TX 与 RX
  的字节数由同一长度决定，`rx` 恰好收满。
- SPI 主模式双线、8 位、CPOL 低、CPHA 1 边沿、MSB 优先、分频
  `SPI_BAUDRATEPRESCALER_16`、CRC 关闭、软件 NSS。
- 两路 DMA 均为 `DMA_NORMAL`、`DMA_MINC_ENABLE`、`DMA_PINC_DISABLE`、
  字节对齐、`DMA_PRIORITY_HIGH`、`DMA_FIFOMODE_DISABLE`。
- 轮询步长为 `HAL_Delay(10)`。4 字节传输的等待主要由这 10 ms 粒度决定，
  `spi_done` 置位后仍要等到下一次轮询才退出。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与 `spi-dma done`，之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 永久等待 `spi_done` | `DMA2_Stream3` / `Stream4` 中断未分发到 `hdmatx` / `hdmarx` | 核对两个 DMA 中断入口与 `HAL_SPI_MspInit` 的绑定 |
| `rx[0]=0x00` 且其余未知 | `rx` 初值清零，DMA 未写入或从设备返回 0 | 补打 `rx[1]` 至 `rx[3]`，确认 DMA 是否写入 |
| 只看到一个接收字节 | `main` 只打印 `rx[0]`，其余字节未打印 | 按 `i = 0` 至 `3` 循环打印全部 `rx` |
| 传输后 CS 保持低电平 | 完成判定前拉高 PA4 的语句被改动 | 保持 `while (!spi_done)` 之后才 `SET` PA4 |
| 字节顺序颠倒 | `SPI_FIRSTBIT_MSB` 被改成 LSB 优先 | 恢复 `SPI_FIRSTBIT_MSB` 再看位序 |

构建 VERIFIED（Round 34）。硬件行为 INCONCLUSIVE：未烧录、未验证
`tx` 的 `DE AD BE EF` 经 DMA2 Stream3 发出、`rx` 的清零初值与 DMA 写入
覆盖情况、`spi_done` 单次置位后进入空闲循环的硬件行为。

## 深度文档（Round 61）

### 原理

本页讲初始化分工与时钟相对分频。`uart_init` 与 `spi_init` 都在
`main.c` 里先配 GPIO，再调 `HAL_UART_Init` 或 `HAL_SPI_Init`；
`stm32f4xx_hal_msp.c` 的 `HAL_UART_MspInit` 只使能 `USART2` 与
`GPIOA` 时钟，不碰引脚。`HAL_SPI_MspInit` 则只使能 `SPI1` 时钟、
初始化 DMA2 Stream3 与 Stream4 并绑定 `hdmatx` / `hdmarx`，
再使能三个中断。`HAL_MspInit` 只使能 `GPIOA` 与 `DMA2` 时钟。

代码里没有 `SystemClock_Config`，`SPI_BAUDRATEPRESCALER_16` 与
115200 波特率都按 `HAL_Init` 留下的默认时钟换算。分频值只决定
相对比例，绝对 SCK 与波特率取决于默认时钟，改分频会按比例
改变 SCK，不会改变 `HAL_Delay(10)` 的 10 ms 等待粒度。
`main` 先 `HAL_Init()`、`uart_init()`、`spi_init()`，打印
`spi-dma start` 后才拉低 PA4 并启动 DMA 传输。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 | SPI1 MOSI | `spi_init` 配 AF5_SPI1，推挽，高速 |
| PA6 | SPI1 MISO | 同上，AF5_SPI1 |
| PA5 | SPI1 SCK | 同上，AF5_SPI1 |
| PA4 | 软件 CS | `spi_init` 配输出推挽上拉，初始 `SET` |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| DMA2 Stream3 | SPI1 TX | `HAL_SPI_MspInit` 配通道 3，内存到外设，优先级 2 |
| DMA2 Stream4 | SPI1 RX | 通道 3，外设到内存，优先级 2 |
| SPI1 IRQ | SPI 中断 | `SPI1_IRQn`，优先级 2 |

### 关键参数与调优

- `spi_init` 在 `HAL_SPI_Init` 之前配好 PA5 至 PA7 与 PA4；
  顺序颠倒会让初始化期间的引脚状态不确定。
- SPI 为主模式双线、8 位、CPOL 低、CPHA 1 边沿、MSB 优先、
  分频 `SPI_BAUDRATEPRESCALER_16`、软件 NSS。改分频只改 SCK 比例。
- `HAL_SPI_MspInit` 里 DMA 优先级均为 2，与 `SPI1_IRQn` 相同；
  `HAL_MspInit` 只开 `DMA2` 时钟，Stream 绑定在 `HAL_SPI_Init`
  触发的 MSP 回调里完成。
- `main` 只传 4 字节 `{0xDE, 0xAD, 0xBE, 0xEF}`，`rx` 初值全 0，
  轮询步长 `HAL_Delay(10)`。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与 `spi-dma done`，
之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 串口无输出但 SPI 有波形 | `uart_init` 的 GPIO 配置放在 `HAL_UART_Init` 之后 | 保持先配 GPIO 再调 `HAL_UART_Init` |
| SCK 频率与预期不符 | 无 `SystemClock_Config`，分频按默认时钟换算 | 确认默认时钟后再换算绝对 SCK |
| 永久等待 `spi_done` | DMA 中断未分发到 `hdmatx` / `hdmarx` | 核对两个 DMA 中断入口与 MSP 绑定 |
| `rx[0]=0x00` | `rx` 初值清零，DMA 未写入或从设备返回 0 | 补打 `rx[1]` 至 `rx[3]` 确认写入 |
| CS 在传输前就拉低 | PA4 的 `RESET` 放在 `spi_init` 里而非 `main` | 保持传输前才 `RESET`、完成后 `SET` |

构建 VERIFIED（Round 34）。硬件行为 INCONCLUSIVE：未烧录、未验证
默认时钟下分频 `SPI_BAUDRATEPRESCALER_16` 的实际 SCK、
`uart_init` 与 `spi_init` 先配 GPIO 再调 HAL 初始化的硬件行为、
以及 `HAL_SPI_MspInit` 绑定 DMA 后单次传输的硬件行为。

## 深度文档（Round 62）

### 原理

本页讲软件片选的生命周期与单字节十六进制打印。`spi_init` 把 PA4 配成
输出推挽上拉并置 `SET`，`main` 传输前才 `RESET`，启动
`HAL_SPI_TransmitReceive_DMA(&spi_handle, tx, rx, 4U)`，随后
`while (!spi_done)` 每轮 `HAL_Delay(10)` 轮询；只有轮询退出后才把
PA4 置回 `SET`。CS 低电平覆盖整个等待期，`spi_done` 永不置位时
CS 保持低电平且没有超时退出路径。`print_hex` 用 `char buf[3]` 存放
`hex[(v >> 4) & 0xFU]`、`hex[v & 0xFU]` 与 `'\n'`，直接调
`HAL_UART_Transmit` 发 3 字节，不走 `uart_write`。`main` 先以
`uart_write` 发 `rx[0]=0x`，再以 `print_hex(rx[0])` 发值与换行。
`tx` 是 `main` 局部数组 `{0xDE, 0xAD, 0xBE, 0xEF}`，`rx` 是局部零初始化
数组，两个数组的生命周期只到 `for (;;)` 空闲循环之前。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 | SPI1 MOSI | `spi_init` 配 AF5_SPI1，推挽，高速 |
| PA6 | SPI1 MISO | 同上，AF5_SPI1 |
| PA5 | SPI1 SCK | 同上，AF5_SPI1 |
| PA4 | 软件 CS | `spi_init` 配输出推挽上拉，初始 `SET`；传输前后由 `main` 切换 |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| DMA2 Stream3 | SPI1 TX | 通道 3，内存到外设，字节对齐，优先级 2 |
| DMA2 Stream4 | SPI1 RX | 通道 3，外设到内存，字节对齐，优先级 2 |
| SPI1 IRQ | SPI 中断 | `SPI1_IRQn`，优先级 2 |

### 关键参数与调优

- 传输长度固定 `4U`，TX 与 RX 共用同一长度；`rx` 只有 `rx[0]` 被打印，
  `rx[1]` 至 `rx[3]` 收到后不可见。
- 轮询步长 `HAL_Delay(10)`，空闲循环 `HAL_Delay(100)`；等待粒度由
  10 ms 决定，与分频 `SPI_BAUDRATEPRESCALER_16` 无关。
- `print_hex` 的掩码 `(v >> 4) & 0xFU` 与 `v & 0xFU` 决定高低半字节顺序；
  交换两处会让每个字节打印为半字节颠倒的十六进制。
- `spi_done` 只置 1 不复位，本例只有一次传输与一次打印。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与 `spi-dma done`，
之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| CS 保持低电平且无输出 | `spi_done` 未置位，轮询无超时，拉高 PA4 的语句不可达 | 核对完成回调与 DMA 中断分发，再考虑加超时 |
| `rx[0]=0x00` | `rx` 局部零初始化，DMA 未写入时打印仍为 0 | 补打 `rx[1]` 至 `rx[3]`，确认 DMA 是否写入 |
| 十六进制半字节颠倒 | `print_hex` 高低半字节取位顺序被改动 | 恢复高半字节先发、低半字节后发 |
| 只看到一个接收字节 | `main` 只调一次 `print_hex(rx[0])` | 按 `i = 0` 至 `3` 循环打印全部 `rx` |

构建 VERIFIED（Round 34）。硬件行为 INCONCLUSIVE：未烧录、未验证
PA4 低电平覆盖整个 `while (!spi_done)` 等待期的硬件行为、
`print_hex` 直接发送 3 字节的打印时序、以及 `rx` 其余三字节
在 DMA 写入后的硬件行为。

## 深度文档（Round 63）

### 原理

本页讲 MSP 侧 DMA 句柄与中断优先级。`HAL_MspInit` 只使能 `GPIOA`
与 `DMA2` 时钟；`HAL_UART_MspInit` 只使能 `USART2` 与 `GPIOA` 时钟，
引脚仍在 `main.c` 的 `uart_init` 里配置。`HAL_SPI_MspInit` 在
`SPI1` 分支里先使能 `SPI1` 与 `GPIOA` 时钟，再初始化两路 DMA：
`dma_tx` 用 `DMA2_Stream3`、通道 `3`、内存到外设，`dma_rx` 用
`DMA2_Stream4`、通道 `3`、外设到内存。两路都取字节对齐、
`PeriphInc` 禁用、`MemInc` 启用、`DMA_NORMAL`、`DMA_PRIORITY_HIGH`、
FIFO 禁用且阈值 `DMA_FIFO_THRESHOLD_FULL`、突发均为 `SINGLE`。
句柄经 `hspi->hdmatx` 与 `hspi->hdmarx` 绑定，三个中断
`DMA2_Stream3_IRQn`、`DMA2_Stream4_IRQn`、`SPI1_IRQn` 统一取
预抢占优先级 `2`、子优先级 `0`。两个 DMA 句柄是 MSP 文件内的
静态量，生命周期覆盖整个运行期。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 | SPI1 MOSI | `spi_init` 配 AF5_SPI1，推挽，高速 |
| PA6 | SPI1 MISO | 同上，AF5_SPI1 |
| PA5 | SPI1 SCK | 同上，AF5_SPI1 |
| PA4 | 软件 CS | `spi_init` 配输出推挽上拉，初始 `SET`；传输前后由 `main` 切换 |
| PA2 / PA3 | USART2 TX / RX | `uart_init` 配 AF7_USART2，115200 8N1 |
| DMA2 Stream3 | SPI1 TX | 通道 3，内存到外设，字节对齐，优先级 2 |
| DMA2 Stream4 | SPI1 RX | 通道 3，外设到内存，字节对齐，优先级 2 |
| SPI1 IRQ | SPI 中断 | `SPI1_IRQn`，优先级 2 |

### 关键参数与调优

- 两路 DMA 共用通道 `3`，靠 Stream 区分方向：Stream3 发、
  Stream4 收；方向字段 `MEMORY_TO_PERIPH` 与
  `PERIPH_TO_MEMORY` 必须与 Stream 一一对应。
- FIFO 禁用时阈值仍写 `DMA_FIFO_THRESHOLD_FULL`，阈值字段
  在禁用状态下不参与搬运；`MemBurst` 与 `PeriphBurst` 均为
  `SINGLE`，一次搬一个字节。
- 三个中断的优先级都是 `(2U, 0U)`，没有用子优先级区分
  SPI 与 DMA；`HAL_MSP` 里不配引脚，只做时钟与 DMA。
- `dma_tx` 与 `dma_rx` 是 MSP 文件作用域静态量，`hdmatx` /
  `hdmarx` 指向它们，`HAL_SPI_Init` 触发绑定后才可启动传输。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与 `spi-dma done`，
之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 发收方向颠倒 | Stream3 与 Stream4 的方向字段互换 | 恢复 Stream3 内存到外设、Stream4 外设到内存 |
| DMA 中断未进入 HAL | 某个 `NVIC` 优先级未设或未使能 | 核对三个中断都取 `(2U, 0U)` 并使能 |
| `hdmatx` / `hdmarx` 为空 | 绑定放在 `HAL_SPI_Init` 之后 | 保持绑定在 `HAL_SPI_MspInit` 里完成 |
| 传输长度与字节数不符 | 两路 DMA 字节对齐被改成半字或字 | 恢复 `DMA_PDATAALIGN_BYTE` 与 `DMA_MDATAALIGN_BYTE` |

构建 VERIFIED（Round 34）。
硬件行为 INCONCLUSIVE：未烧录、未验证 DMA2 Stream3 与 Stream4 共用通道 3 时方向绑定的硬件行为、三个中断统一取优先级 `(2U, 0U)` 的硬件行为、以及 FIFO 禁用下阈值 `FULL` 的实际影响。

## 深度文档（Round 64）

### 原理

本页讲 SPI 时序配置、片选的软件控制与单次传输流程。
`spi_init` 把 SPI1 配为 `SPI_MODE_MASTER`、`SPI_DIRECTION_2LINES`、
`SPI_DATASIZE_8BIT`，极性 `SPI_POLARITY_LOW` 与相位
`SPI_PHASE_1EDGE` 即空闲低电平、第一个边沿采样，数据
`SPI_FIRSTBIT_MSB` 先发高位，`TIMode` 与 CRC 均关闭。
时钟分频取 `SPI_BAUDRATEPRESCALER_16`，即 SPI 外设时钟
除以 16；代码没有 `SystemClock_Config`，外设时钟沿用
`HAL_Init` 默认，绝对时钟数值不在代码中给出。

片选用软件方式：`SPI_NSS_SOFT` 关闭硬件 NSS，PA4 在
`spi_init` 里配为推挽输出、上拉、初始置高。`main` 发起
传输前把 PA4 拉低，`HAL_SPI_TransmitReceive_DMA` 发 4 字节
后轮询 `spi_done`，完成回调置位后才把 PA4 拉高。发送
数据固定为 `{0xDE, 0xAD, 0xBE, 0xEF}`，接收缓冲先清零，
只打印 `rx[0]` 的十六进制，`rx[1]` 至 `rx[3]` 不输出。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA5 / PA6 / PA7 | SPI1 | `spi_init` 配 AF5_SPI1，推挽，高速 |
| PA4 | 软件片选 CS | 推挽输出，上拉，默认高电平 |
| PA2 | USART2 TX | `uart_init` 配 AF7_USART2，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 分频 `SPI_BAUDRATEPRESCALER_16` 只给出除数 16，改分频
  只影响速率与时序裕量，不改变 `DE AD BE EF` 的字节顺序。
- 极性与相位成对出现：`SPI_POLARITY_LOW` 配
  `SPI_PHASE_1EDGE`；改其中一个会让对端在错误边沿采样。
- PA4 上拉且默认高电平，传输期间才拉低；去掉上拉后
  空闲电平由外部电路决定，片选状态不再确定。
- 完成等待用 `while (!spi_done) HAL_Delay(10)`，粒度
  10 ms；`spi_done` 只在 `HAL_SPI_TxRxCpltCallback` 且
  实例为 `SPI1` 时置 1。
- `print_hex` 输出两位大写十六进制加换行，`rx[0]` 以外
  的字节即使收到也不打印，调试时只能看到首字节。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与 `spi-dma done`，
之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 对端收到的数据位错位 | `SPI_FIRSTBIT_MSB` 被改成 LSB | 恢复先发高位，与对端对齐 |
| 对端采样到错误电平 | `SPI_POLARITY_LOW` 或 `SPI_PHASE_1EDGE` 被改 | 恢复空闲低电平、第一边沿采样 |
| 传输后对端仍认为未选中 | PA4 拉高被删除或上拉去掉 | 保持完成回调后拉高、上拉默认高 |
| 只能看到首字节回显 | 只打印 `rx[0]`，其余字节不输出 | 属于演示范围，需要时补打印 `rx[1]` 至 `rx[3]` |
| 等待时间明显超过传输 | `HAL_Delay(10)` 的 10 ms 轮询粒度 | 保持 10 ms 轮询，传输本身远短于粒度 |

构建 VERIFIED（Round 34）。
硬件行为 INCONCLUSIVE：未烧录、未验证分频 16 下 SPI 时钟与对端采样边沿的硬件行为、PA4 软件片选拉低与拉高的时序、以及只打印 `rx[0]` 时其余字节的硬件行为。

## 深度文档（Round 65）

### 原理

本页讲 MSP 中的 DMA 配置、GPIO 与时钟的分工，以及
单次传输的标志语义。`HAL_MspInit` 只使能 `GPIOA`
与 `DMA2` 时钟；`HAL_UART_MspInit` 只使能 USART2
与 `GPIOA` 时钟。引脚配置都在 `main.c`：`uart_init`
配 PA2、PA3，`spi_init` 配 PA7、PA6、PA5 与 PA4。
`HAL_SPI_MspInit` 只处理 DMA：TX 用 DMA2 Stream3、
RX 用 DMA2 Stream4，两者都用通道 3，字节对齐，
`PeriphInc` 关闭、`MemInc` 打开，模式 `DMA_NORMAL`，
优先级 `DMA_PRIORITY_HIGH`，FIFO 关闭，突发均为
`SINGLE`。两个流的 NVIC 优先级都是 `(2U, 0U)`，
SPI1 中断同为 `(2U, 0U)`，并把句柄链接为
`hspi->hdmatx` 与 `hspi->hdmarx`。

`spi_done` 是静态 `volatile`，初值 0，只在
`HAL_SPI_TxRxCpltCallback` 且实例为 `SPI1` 时置 1，
代码从不复位它。`main` 只发起一次 4 字节传输，
等待完成后打印 `rx[0]`，然后进入 `HAL_Delay(100)`
的空闲循环。`print_hex` 发 3 字节：高半字节、低
半字节与 `'\n'`，两位大写十六进制。接收缓冲在
`main` 中以 `{0, 0, 0, 0}` 初始化，`rx[1]` 至
`rx[3]` 即使收到也不打印。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 / PA6 / PA5 | SPI1 MOSI / MISO / SCK | `spi_init` 配 AF5_SPI1，推挽，高速 |
| PA4 | 软件片选 CS | 推挽输出，上拉，默认高电平 |
| PA2 | USART2 TX | `uart_init` 配 AF7_USART2，115200 8N1 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| DMA2 Stream3 / Stream4 | SPI TX / RX | 通道 3，字节对齐，优先级 `(2U, 0U)` |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |

### 关键参数与调优

- DMA 配置只在 MSP 的 `HAL_SPI_MspInit` 中完成；
  改流或通道时要同时改 `DMA2_Stream3_IRQHandler`
  与 `DMA2_Stream4_IRQHandler` 的分发。
- `DMA_NORMAL` 与 `spi_done` 不复位使本例为单发；
  再次发起传输前要先复位标志，否则等待循环
  立即通过。
- 片选在发起传输前拉低，完成等待后拉高；回调
  未到达时 PA4 保持低电平。
- `print_hex` 只输出两位十六进制加换行，调试
  时只能看到首字节。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x..` 与
`spi-dma done`，之后空闲循环无输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 程序停在等待循环且 PA4 保持低 | 完成回调未到达，`spi_done` 未置位 | 核对 DMA 中断优先级与 `hdmatx`、`hdmarx` 链接 |
| `rx[0]` 反映总线电平而非回环数据 | 没有对端设备驱动 MISO | 知晓打印的是总线实际收到的数据 |
| 再次传输时等待立即通过 | `spi_done` 从未复位 | 发起前复位 `spi_done` |
| 只能看到首字节 | 只打印 `rx[0]` | 属于演示范围，需要时补打印其余字节 |

构建 VERIFIED（Round 34）。
硬件行为 INCONCLUSIVE：未烧录、未验证 DMA2 Stream3 与 Stream4 通道 3 配置下 4 字节传输的硬件行为、单发 `spi_done` 标志在真实中断下的硬件行为、以及无对端设备时 MISO 的硬件行为。

## 深度文档（Round 66）

### 原理

本页讲一次传输的时序、片选的生命周期与无
对端时的接收语义。`spi_init` 把 PA7、PA6、PA5
配为 `GPIO_AF5_SPI1` 的 MOSI、MISO、SCK，
PA4 配为上拉输出的软件片选并初始拉高。
`spi_handle` 为主模式、双线、8 位、CPOL 低、
CPHA 首沿采样、MSB 先行、预分频 16、硬件
NSS 关闭、CRC 关闭。`main` 先把 PA4 拉低，
再调用 `HAL_SPI_TransmitReceive_DMA` 发出
`DE AD BE EF` 四字节，等待 `spi_done` 置位
后把 PA4 拉高，打印 `rx[0]` 后进入空闲循环。

等待循环以 `HAL_Delay(10)` 轮询 `spi_done`，
无超时；`spi_done` 只在
`HAL_SPI_TxRxCpltCallback` 且实例为 `SPI1`
时置 1，代码从不复位它。`print_hex` 发三个
字节：高半字节、低半字节与 `'\n'`。本实例
没有接从设备，MISO 引脚 PA6 没有上拉或下拉，
`rx` 四字节读到的是悬空总线电平，不是对端
的应答；`rx[1]` 至 `rx[3]` 即使收到也不打印。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 | SPI1 MOSI | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA6 | SPI1 MISO | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA5 | SPI1 SCK | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA4 | 软件 CS | 推挽输出，上拉，初始拉高 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| DMA | TX / RX | DMA2 Stream3 / Stream4，通道 3，`DMA_NORMAL`，优先级 HIGH |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 预分频 `SPI_BAUDRATEPRESCALER_16` 决定 SCK
  频率；本实例无 `SystemClock_Config`，时钟
  为 `HAL_Init` 默认值，改动预分频前先确认
  APB2 时钟。
- CPOL 低、CPHA 首沿即模式 0；换从设备时
  先核对从设备的 CPOL/CPHA 与 MSB/LSB 顺序。
- 传输长度固定为 4 字节，`tx` 与 `rx` 都是
  `main` 栈上数组；扩长时同步改动两个数组
  与调用长度。
- DMA 两个流的 NVIC 优先级都是 `(2U, 0U)`，
  与 `SPI1_IRQn` 相同；`spi_done` 是单发
  标志，第二次传输需要复位该标志。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后
`rx[0]=0x` 加两位大写十六进制与换行，
最后 `spi-dma done`。无从设备时 `rx[0]` 的
取值不代表任何器件响应。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 打印 `spi-dma start` 后无后续输出 | `spi_done` 未置位，等待循环无超时 | 检查 DMA2 Stream3/Stream4 中断使能与 `HAL_SPI_TxRxCpltCallback` |
| `rx[0]` 恒为 `FF` 或 `00` | MISO 悬空，读到固定电平 | 接入从设备或在 PA6 明确上下拉后再解读 |
| 从设备收不到数据 | 片选时序或模式不符 | 确认 PA4 拉低先于 DMA 启动、拉高在完成后，核对 CPOL/CPHA |
| 串口无输出 | PA2 未接串口适配器 TX 或波特率不符 | 确认 115200 8N1 与共地，检查 `uart_init` 的 AF7 配置 |

构建 VERIFIED（Round 34）。
硬件行为 INCONCLUSIVE：未烧录、未验证预分频 16 下 SCK 频率的硬件行为、无超时等待循环在中断丢失时的硬件行为、以及无对端设备时 MISO 悬空电平的硬件行为。

## 深度文档（Round 67）

### 原理

本页讲 DMA 流的配置分工、
全双工语义与时钟换算的
边界。`HAL_SPI_MspInit`
配置两个 DMA 流：发送
DMA2 Stream3、通道 3、
内存到外设；接收 DMA2
Stream4、通道 3、外设到
内存。两者都为
`DMA_NORMAL`、优先级 HIGH、
FIFO 关闭、突发 `SINGLE`、
字节对齐、外设不增量、
内存增量。三个 NVIC
（Stream3、Stream4、SPI1）
优先级都是 `(2U, 0U)`。
`HAL_UART_MspInit` 只
使能 USART2 与 GPIOA
时钟，PA2/PA3 与 SPI
引脚都在 `main.c` 里配置。

`HAL_SPI_TransmitReceive_DMA`
是全双工：发送与接收同
时进行，`rx` 收到的是
MISO 在每个时钟沿的电平，
与 `tx` 内容无关。片选
为软件 NSS：`spi_init`
把 PA4 配为上拉输出并
拉高，`main` 拉低后再
启动 DMA，`spi_done` 置位
后拉高。`spi_done` 只在
`HAL_SPI_TxRxCpltCallback`
且实例为 `SPI1` 时置 1，
代码从不复位。`tx` 与
`rx` 都是 `main` 栈上
4 字节数组，只打印
`rx[0]`。

时钟换算分两类：UART
波特率由 HAL 按实际内核
时钟生成，分频值不影响
波特率；SPI 预分频直接
除以 APB2 时钟。复位默认
状态 APB2 为 16 MHz，
预分频 16 时 SCK 为
1 MHz；无 `SystemClock_Config`
时该值来自复位默认值，
不是实测。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 | SPI1 MOSI | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA6 | SPI1 MISO | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA5 | SPI1 SCK | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA4 | 软件 CS | 推挽输出，上拉，初始拉高 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| DMA | TX / RX | DMA2 Stream3 / Stream4，通道 3，`DMA_NORMAL`，优先级 HIGH |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 预分频 16 只决定 SCK
  与 APB2 的比例；改时钟
  配置后按新 APB2 重新
  换算绝对 SCK。
- CPOL 低、CPHA 首沿
  为模式 0，MSB 先行；
  换从设备时先核对模式
  与位序。
- DMA 流均为 `DMA_NORMAL`
  单发；第二次传输需要
  复位 `spi_done` 并重新
  拉低片选。
- `HAL_SPI_Init` 的返回
  值不检查，等待循环无
  超时。

### 预期输出与故障排查

预期输出：`spi-dma start`，
随后 `rx[0]=0x` 加两位
大写十六进制与换行，
最后 `spi-dma done`。
无从设备时 `rx[0]` 只
反映 MISO 悬空电平。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| SCK 频率与预期不符 | 预分频按 APB2 换算，APB2 为复位默认值 | 按复位默认 16 MHz 换算，或先确认实际 APB2 时钟 |
| `rx[0]` 恒为 `FF` 或 `00` | MISO 悬空，读到固定电平 | 接入从设备或在 PA6 明确上下拉后再解读 |
| 打印 `spi-dma start` 后卡住 | `spi_done` 未置位，等待循环无超时 | 检查 DMA2 Stream3/Stream4 中断与完成回调 |
| 从设备收不到数据 | 片选时序或模式不符 | 确认 PA4 拉低先于 DMA 启动、拉高在完成后，核对模式 0 |

构建 VERIFIED（Round 34）。
硬件行为 INCONCLUSIVE：未烧录、未验证复位默认 APB2 下预分频 16 的 SCK、DMA 流配置在真实中断下的硬件行为、以及全双工接收在无对端时的硬件行为。
## 深度文档（Round 68）

### 原理

本页讲传输长度与时钟
数、轮询粒度与接收
字节的去向。`main` 发
4 字节 `tx = {0xDE, 0xAD,
0xBE, 0xEF}`，接收
`rx[4]`，只打印 `rx[0]`；
`rx[1]` 至 `rx[3]` 收到
后不打印、不检查。
数据为 8 位，4 字节
共 32 个 SCK 时钟；
复位默认 APB2 为
16 MHz、预分频 16 时
SCK 为 1 MHz，传输
本身约 32 µs。主循环
用 `while (!spi_done)`
加 `HAL_Delay(10)` 轮
询，粒度 10 ms 远大于
传输时间，实际等待
由轮询决定。

`spi_done` 只在
`HAL_SPI_TxRxCpltCallback`
且实例为 `SPI1` 时置
1，代码从不复位，
`main` 完成一次传输
后进入 `HAL_Delay(100)`
空闲循环，不再启动
第二次传输。`HAL_SPI_
TransmitReceive_DMA` 与
`HAL_SPI_Init` 的返回值
不检查。`print_hex` 输出
两位大写十六进制加
换行。MSP 的 `HAL_MspInit`
使能 DMA2 时钟；
`HAL_UART_MspInit` 只
使能 USART2 与 GPIOA
时钟，PA2/PA3 与 SPI
引脚都在 `main.c` 里
配置。两个 DMA 流的
`FIFOThreshold` 设为
`FULL`，但 `FIFOMode`
为关闭，阈值不参与
传输。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 | SPI1 MOSI | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA6 | SPI1 MISO | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA5 | SPI1 SCK | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA4 | 软件 CS | 推挽输出，上拉，初始拉高 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| DMA | TX / RX | DMA2 Stream3 / Stream4，通道 3，`DMA_NORMAL`，优先级 HIGH |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

### 关键参数与调优

- 4 字节 8 位传输共
  32 个时钟；改长度
  时按字节数乘 8
  估算 SCK 时钟数。
- 轮询粒度 10 ms 决定
  观测到的等待时间，
  不是传输耗时；需
  量化传输时间时改
  用计数器或回调时戳。
- 只打印 `rx[0]`；需要
  校验整帧时打印或
  比对 `rx[1]` 至 `rx[3]`。
- `spi_done` 不复位，
  第二次传输必须先
  清标志再重新拉低
  片选。

### 预期输出与故障排查

预期输出：`spi-dma start`，
随后 `rx[0]=0x` 加两位
大写十六进制与换行，
最后 `spi-dma done`。
无从设备时 `rx[0]` 只
反映 MISO 悬空电平。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 等待时间约 10 ms 量级 | 轮询粒度 10 ms 大于 32 µs 传输 | 以轮询粒度理解等待，勿当作传输耗时 |
| `rx[1]` 至 `rx[3]` 无输出 | 代码只打印 `rx[0]` | 需要整帧时补打印其余字节 |
| 改长度后 `rx[0]` 不变 | 只看首字节，尾部差异未观测 | 比对全部接收字节后再判断 |
| 第二次传输无反应 | `spi_done` 未复位 | 先清 `spi_done` 再重新启动 DMA |

构建 VERIFIED（Round 34）。
硬件行为 INCONCLUSIVE：未烧录、未验证 32 个时钟传输在真实 SCK 下的硬件行为、轮询粒度对完成观测的影响、以及 `rx[1]` 至 `rx[3]` 未打印时的硬件行为。

## 深度文档（Round 69）

### 原理

本页讲从设备角度看这条传输。SPI1 工作在主模式、双线全双工、8 位、MSB 先行，`CLKPolarity` 为低、`CLKPhase` 为 1 边沿，即模式 0：空闲时 SCK 为低，第一个边沿采样。预分频为 16，复位默认 APB2 为 16 MHz 时 SCK 为 1 MHz。片选是软件控制的 PA4，初始拉高，传输前拉低，`spi_done` 置位后拉高。DMA 把 `DE AD BE EF` 送出并同时把 MISO 上的字节收进 `rx[4]`，方向由 `HAL_SPI_TransmitReceive_DMA` 的两个 DMA 流分工：DMA2 Stream3 负责发送，DMA2 Stream4 负责接收。

本例没有接从设备，PA6 的 MISO 悬空，`rx[0]` 只反映悬空电平。只打印 `rx[0]`，`rx[1]` 至 `rx[3]` 收到后不打印。`spi_done` 只在 `HAL_SPI_TxRxCpltCallback` 且实例为 SPI1 时置 1，代码从不复位它，传输完成后进入 `HAL_Delay(100)` 空闲循环，不再启动第二次传输。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 | SPI1 MOSI | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA6 | SPI1 MISO | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA5 | SPI1 SCK | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA4 | 软件 CS | 推挽输出，上拉，初始拉高 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| DMA | TX / RX | DMA2 Stream3 / Stream4，通道 3，`DMA_NORMAL`，优先级 HIGH，NVIC 优先级 `(2U, 0U)` |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

SPI 与串口引脚都在 `main.c` 里配置，`stm32f4xx_hal_msp.c` 只使能时钟并绑定 DMA 流。八个实例中没有 `SystemClock_Config`，SCK 频率取复位默认 APB2 的算术结果。

### 关键参数与调优

- 预分频决定 SCK：复位默认 APB2 为 16 MHz 时，预分频 16 得 1 MHz，预分频 8 得 2 MHz，预分频 32 得 500 kHz。接真实从设备时先按设备手册把 SCK 压到上限以内，再提高。
- 传输长度由 `HAL_SPI_TransmitReceive_DMA` 的长度参数决定，当前为 4 字节、32 个 SCK 时钟。改长度时片选的拉低与拉高仍包住整个 DMA 传输。
- 两个 DMA 流的 `FIFOMode` 为关闭，`FIFOThreshold` 的 `FULL` 设置不参与传输。`DMA_NORMAL` 是单发模式，传输完成后流自动停下。
- 轮询用 `while (!spi_done)` 加 `HAL_Delay(10)`，观测等待由 10 ms 粒度决定，不是传输耗时。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x` 加两位大写十六进制与换行，最后 `spi-dma done`。无从设备时 `rx[0]` 的值由 MISO 悬空电平决定，不应解读为设备数据。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 程序停在传输等待处 | DMA 完成回调未触发，NVIC 或 DMA 绑定未生效 | 核对 MSP 中的 DMA 流绑定与中断使能 |
| `rx[0]` 为 `00` 或 `FF` | MISO 悬空，`rx[1]` 至 `rx[3]` 未打印 | 接从设备并打印全部接收字节后再判断 |
| 片选一直拉低 | 传输未完成，`spi_done` 未置位 | 先查完成回调，再处理片选 |
| 第二次传输无反应 | `spi_done` 未复位 | 先清 `spi_done` 再重新启动 DMA |
| 从设备收不到数据 | 模式不是模式 0，或 SCK 超过设备上限 | 核对 `CLKPolarity`、`CLKPhase` 与预分频 |

构建 VERIFIED（Round 34）。
硬件行为 INCONCLUSIVE：未烧录、未验证模式 0 与 1 MHz SCK 在真实从设备下的硬件行为、悬空 MISO 的读数、以及单发 DMA 完成回调的硬件行为。

## 深度文档（Round 70）

### 原理

本页讲 DMA 流的配置细节与完成信号的唯一来源。SPI1 工作在主模式、双线全双工、8 位、MSB 先行，模式 0，预分频 16。发送与接收各用一条 DMA 流：DMA2 Stream3 负责发送，DMA2 Stream4 负责接收，两条流都用通道 3，靠流号区分请求。两条流的配置相同：外设不自增、内存自增、字节对齐、单突发、`DMA_NORMAL` 单发、优先级 HIGH、FIFO 关闭。`FIFOThreshold` 设为 `FULL` 但 FIFO 关闭时不参与传输。

完成信号只来自 `HAL_SPI_TxRxCpltCallback` 中实例为 SPI1 时的 `spi_done = 1U`。代码没有 `HAL_SPI_ErrorCallback`，`HAL_SPI_TransmitReceive_DMA` 的返回值也不检查；传输出错时 `spi_done` 不会置位，主循环停在 `while (!spi_done)` 加 `HAL_Delay(10)` 的等待里。`print_hex` 输出两位大写十六进制加一个换行符，不带回车。`rx` 缓冲初始化为全零，传输前拉低 PA4，`spi_done` 置位后拉高。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA7 | SPI1 MOSI | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA6 | SPI1 MISO | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA5 | SPI1 SCK | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA4 | 软件 CS | 推挽输出，上拉，初始拉高 |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2 |
| DMA | TX / RX | DMA2 Stream3 / Stream4，通道 3，`DMA_NORMAL`，优先级 HIGH，NVIC 优先级 `(2U, 0U)` |
| 器件 | STM32F407 | `STM32F407xx`，链接脚本 `stm32f407.ld` |
| FLASH / RAM | 程序与数据 | `0x08000000` 1 MiB / `0x20000000` 128 KiB |

SPI 与串口引脚都在 `main.c` 里配置，`stm32f4xx_hal_msp.c` 只使能时钟并绑定 DMA 流。八个实例中没有 `SystemClock_Config`，SCK 频率取复位默认 APB2 的算术结果。

### 关键参数与调优

- 传输长度由 `HAL_SPI_TransmitReceive_DMA` 的长度参数决定，当前为 4 字节、32 个 SCK 时钟；复位默认 APB2 为 16 MHz 时预分频 16 得 1 MHz SCK，传输约 32 µs，而轮询用 `HAL_Delay(10)`，观测等待由 10 ms 粒度决定。
- `spi_done` 只置 1 不复位，传输完成后进入 `HAL_Delay(100)` 空闲循环，不再启动第二次传输；要再次传输先清 `spi_done` 并重新拉低 CS。
- 两个 DMA 流的 `FIFOMode` 为关闭，`FIFOThreshold` 的 `FULL` 设置不参与传输。`DMA_NORMAL` 是单发模式，传输完成后流自动停下。
- 预分频决定 SCK：预分频 16 得 1 MHz，预分频 8 得 2 MHz，预分频 32 得 500 kHz。接真实从设备时先按设备手册把 SCK 压到上限以内。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0x` 加两位大写十六进制与换行，最后 `spi-dma done`。无从设备时 `rx[0]` 的值由 MISO 悬空电平决定，不应解读为设备数据。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 程序停在传输等待处 | DMA 完成回调未触发，或传输出错且无错误回调 | 核对 MSP 中的 DMA 流绑定与中断使能 |
| `rx[0]` 为 `00` 或 `FF` | MISO 悬空，`rx[1]` 至 `rx[3]` 未打印 | 接从设备并打印全部接收字节后再判断 |
| 片选一直拉低 | 传输未完成，`spi_done` 未置位 | 先查完成回调，再处理片选 |
| 第二次传输无反应 | `spi_done` 未复位 | 先清 `spi_done` 再重新启动 DMA |
| 从设备收不到数据 | 模式不是模式 0，或 SCK 超过设备上限 | 核对 `CLKPolarity`、`CLKPhase` 与预分频 |

构建 VERIFIED（Round 34）。
硬件行为 INCONCLUSIVE：未烧录、未验证 DMA 流配置与单发完成回调在真实从设备下的硬件行为、悬空 MISO 的读数、以及传输出错时等待行为的硬件行为。

## 深度文档（Round 71）

### 原理

本页讲回环自测与 GPIO 配置归属。`spi_init` 用软件片选：`spi_handle.Init.NSS = SPI_NSS_SOFT`，PA4 是普通推挽输出，初始置高。主循环先拉低 PA4，再调用 `HAL_SPI_TransmitReceive_DMA` 发 4 字节并同时接收 4 字节，轮询 `spi_done` 后拉高 PA4。DMA 完成到拉高之间最多多等一个 `HAL_Delay(10)` 周期，片选低电平时间是传输时间加轮询余量。没有真实从设备时可把 MISO（PA6）与 MOSI（PA7）用杜邦线短接做回环自测：主控制器发出的每个字节经回环回到接收端，`rx[0]` 应为 `0xDE`，`rx[1]` 至 `rx[3]` 应依次为 `0xAD`、`0xBE`、`0xEF`。本例只打印 `rx[0]`，其余 3 个字节已由 DMA 收进 `rx[]`，未显示。

GPIO 配置归属与 `f429-chars` 相反：本例 `uart_init` 与 `spi_init` 在 `main.c` 里直接配置 PA2/PA3、PA7/PA6/PA5、PA4，`HAL_UART_MspInit` 与 `HAL_SPI_MspInit` 只使能时钟并初始化 DMA 流。复用本例代码时，引脚配置跟在 `main.c` 里，不在 MSP 文件里。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| PA7 | SPI1 MOSI | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA6 | SPI1 MISO | 同上，AF5_SPI1；回环自测时接 PA7 |
| PA5 | SPI1 SCK | 同上，AF5_SPI1 |
| PA4 | 软件片选 CS | 推挽输出，上拉，高速；初始高电平 |
| DMA | 发送 / 接收 | DMA2 Stream3 / Stream4，通道 3，字节对齐，`DMA_NORMAL`，优先级 HIGH，FIFO 关闭 |

SPI 模式 0（`CLKPolarity` 低、`CLKPhase` 第一沿），预分频 16，8 位，MSB 先行，`NSS` 软件控制，CRC 关闭。

### 关键参数与调优

- 回环自测只验证主控制器与 DMA 路径，不验证从设备协议；要测从设备需接真实器件并核对模式与 SCK 上限。
- 片选低电平包含轮询余量，时序敏感的从设备需在 DMA 完成回调里直接释放片选。
- `rx[1]` 至 `rx[3]` 已接收未打印，扩充 `print_hex` 循环即可显示全部 4 字节。
- GPIO 配置在 `main.c`，把引脚搬到 MSP 时需同步移动 `uart_init` 与 `spi_init` 的 `HAL_GPIO_Init` 调用。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0xXX` 一行，再打印 `spi-dma done`，之后进入 100 ms 空闲循环。回环自测时 `XX` 应为 `DE`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 回环时 `rx[0]` 不是 `DE` | PA6 与 PA7 未短接，或 SCK 极性相位不符 | 核对回环接线与模式 0 配置 |
| 只看到 `rx[0]` | 代码只打印首字节 | 扩充打印循环显示 `rx[1]` 至 `rx[3]` |
| 片选低电平偏长 | 轮询 `spi_done` 的 10 ms 粒度 | 在完成回调里释放片选 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 71，`arm-none-eabi-size`：text 35736，data 9，bss 1388，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证回环自测与软件片选时序在真实 SPI 链路上的硬件行为。

## 深度文档（Round 72）

### 原理

本页讲一次性传输的生命周期与 SCK 时钟推导。`main` 在启动后只做一次传输：拉低 PA4，调用 `HAL_SPI_TransmitReceive_DMA` 发 4 字节并同时接收 4 字节，轮询 `spi_done` 后拉高 PA4，打印 `rx[0]`，随后进入 `HAL_Delay(100)` 的空闲循环，永不再次传输。`spi_done` 初值 0，只在 `HAL_SPI_TxRxCpltCallback` 里置 1，代码里没有清零它的地方，所以若直接追加第二次传输，`while (!spi_done)` 会立刻退出，片选在传输开始前就被拉高。`HAL_SPI_TransmitReceive_DMA` 的返回值未检查，`HAL_SPI_ErrorCallback` 未实现，传输出错时 `spi_done` 不置位，主循环会一直轮询。SCK 频率由预分频决定：`BaudRatePrescaler` 为 16，复位默认 APB2 时钟 16 MHz（HSI，预分频 1）除以 16 得 1 MHz，时钟周期 1 µs，4 字节共 32 个时钟约 32 µs。`main.c` 没有 `SystemClock_Config`，一旦改动系统时钟，SCK 随 APB2 时钟同比例变化。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| PA7 | SPI1 MOSI | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA6 | SPI1 MISO | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA5 | SPI1 SCK | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA4 | 软件片选 CS | 推挽输出，上拉，高速；初始高电平 |
| DMA | 发送 / 接收 | DMA2 Stream3 / Stream4，通道 3，字节对齐，`DMA_NORMAL`，优先级 HIGH，FIFO 关闭 |

SPI 模式 0（`CLKPolarity` 低、`CLKPhase` 第一沿），预分频 16，8 位，MSB 先行，`NSS` 软件控制，CRC 关闭。`HAL_SPI_MspInit` 使能 SPI1 与 DMA2 时钟，NVIC 优先级均为 2、子优先级 0：`DMA2_Stream3_IRQn`、`DMA2_Stream4_IRQn`、`SPI1_IRQn`。`tx` 与 `rx` 是 `main` 的栈上数组，`tx` 固定为 `0xDE`、`0xAD`、`0xBE`、`0xEF`。

### 关键参数与调优

- 传输只执行一次且 `spi_done` 不复位：要做周期传输需在每次传输前清零 `spi_done`，并重新拉低片选。
- `HAL_SPI_TransmitReceive_DMA` 返回值未检查：生产实现需检查返回值并实现错误回调，否则出错时主循环永久等待。
- SCK 1 MHz 是复位默认时钟下的推导值：改系统时钟后先按 APB2 实际频率除以预分频复核 SCK 上限。
- 发送与接收共用通道 3、两个流的 NVIC 优先级相同：调优先级时先确认两个流与 SPI1 中断的相对顺序。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0xXX` 一行，再打印 `spi-dma done`，之后进入 100 ms 空闲循环，串口不再有新输出。传输只在启动后发生一次。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 追加第二次传输后片选立即拉高 | `spi_done` 未清零，等待循环直接退出 | 每次传输前把 `spi_done` 置 0 |
| 传输出错后串口停在 `spi-dma start` | 无错误回调，`spi_done` 永久为 0 | 实现 `HAL_SPI_ErrorCallback` 并检查传输返回值 |
| 改时钟后从设备收不到数据 | SCK 随 APB2 变化超出从设备上限 | 按实际 APB2 频率复核预分频 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 72，`arm-none-eabi-size`：text 35736，data 9，bss 1388，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证一次性传输生命周期与 SCK 推导在真实 SPI 链路上的硬件行为。

## 深度文档（Round 73）

### 原理

本页讲配置结构体复用与只看首字节。`spi_init` 用同一个 `GPIO_InitTypeDef gpio` 依次配置 PA7、PA6、PA5 为 `GPIO_AF5_SPI1` 的推挽输出，接着把 PA4 改成推挽输出、带上拉；这时 `gpio.Alternate` 仍残留 `GPIO_AF5_SPI1`，输出模式下 `Alternate` 不参与引脚配置，所以片选行为不受残留字段影响。`uart_init` 同样复用 `gpio` 配置 PA2 与 PA3，两次都是 `GPIO_AF7_USART2`，残留字段与目标一致。传输本身只看首字节：`rx[4]` 初始化为全 0，`HAL_SPI_TransmitReceive_DMA` 同时收发 4 字节，`spi_done` 置位后只打印 `rx[0]`，`rx[1]` 至 `rx[3]` 已被 DMA 收到却不打印。发送数据是固定的 `0xDE`、`0xAD`、`0xBE`、`0xEF`，MSB 先行，所以回环接法下 `rx[0]` 应为 `0xDE`；从设备不驱动 MISO 时 `rx[0]` 保持初值 0，打印出的 `0x00` 反映的是初值而非收到的数据。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | 同上，AF7_USART2；本例只发送，不接收 |
| PA7 | SPI1 MOSI | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA6 | SPI1 MISO | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA5 | SPI1 SCK | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA4 | 软件片选 CS | 推挽输出，上拉，高速；初始高电平 |
| DMA | 发送 / 接收 | DMA2 Stream3 / Stream4，通道 3，字节对齐，`DMA_NORMAL`，优先级 HIGH，FIFO 关闭 |

SPI 模式 0（`CLKPolarity` 低、`CLKPhase` 第一沿），预分频 16，8 位，MSB 先行，`NSS` 软件控制，CRC 关闭。`HAL_SPI_MspInit` 使能 SPI1 与 DMA2 时钟，NVIC 优先级均为 2、子优先级 0：`DMA2_Stream3_IRQn`、`DMA2_Stream4_IRQn`、`SPI1_IRQn`。`tx` 与 `rx` 是 `main` 的栈上数组，`tx` 固定为 `0xDE`、`0xAD`、`0xBE`、`0xEF`。

### 关键参数与调优

- `GPIO_InitTypeDef` 复用时残留字段只在模式匹配时无害：给 PA4 换成输入模式时必须重新设置 `Alternate` 与 `Pull`，否则残留的 AF5 配置会被采用。
- 只打印 `rx[0]`：要确认整帧需把打印循环扩到 4 个字节，`rx[1]` 至 `rx[3]` 的初值同样为 0。
- 发送数据固定为 `0xDEADBEEF`：改发送数据后回环期望值随首字节变化，先记录首字节再改。
- `spi_done` 不复位且传输只做一次：追加传输前需清零标志并重新拉低片选。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0xXX` 一行，再打印 `spi-dma done`，之后进入 100 ms 空闲循环，串口不再有新输出。MISO 与 MOSI 直接回环时 `rx[0]` 为 `0xDE`。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| `rx[0]` 恒为 `0x00` | 从设备未驱动 MISO，`rx` 保持零初值 | 检查 MISO 接线与从设备是否在片选有效期间输出 |
| 只看到首字节，其余字节无从核对 | 代码只打印 `rx[0]` | 扩充打印循环显示 `rx[1]` 至 `rx[3]` |
| PA4 改为输入后行为异常 | 复用的 `gpio` 残留 `Alternate` 为 AF5 | 换模式时重新设置 `Alternate`、`Mode` 与 `Pull` |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 73，`arm-none-eabi-size`：text 35736，data 9，bss 1388，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证配置结构体复用与只看首字节在真实 SPI 链路上的硬件行为。

## 深度文档（Round 74）

### 原理

本页讲 DMA 句柄归属与片选时序。`dma_tx` 与 `dma_rx` 是 `stm32f4xx_hal_msp.c` 的文件作用域静态量，`HAL_SPI_MspInit` 在其中完成 `HAL_DMA_Init` 并把地址挂到 `hspi->hdmatx` 与 `hspi->hdmarx`，`main.c` 从不直接编程 DMA 寄存器。两个流均为通道 3、字节对齐、`DMA_NORMAL`、优先级 HIGH、FIFO 关闭，`FIFOThreshold` 虽填 `DMA_FIFO_THRESHOLD_FULL`，FIFO 关闭时该字段不参与传输；`PeriphInc` 关闭、`MemInc` 打开，`MemBurst`/`PeriphBurst` 均为 `DMA_MBURST_SINGLE`/`DMA_PBURST_SINGLE`。片选由软件 GPIO 控制：`spi_init` 初始拉高 PA4，`main` 在调用 `HAL_SPI_TransmitReceive_DMA` 之前拉低，`spi_done` 置位并轮询 `HAL_Delay(10)` 超时后才拉高。`SPI1_IRQHandler`、`DMA2_Stream3_IRQHandler`、`DMA2_Stream4_IRQHandler` 三个中断入口都只转发给 HAL，`HAL_SPI_TxRxCpltCallback` 检查 `Instance == SPI1` 后置 `spi_done`。`print_hex` 用 `char buf[3]` 输出两位大写十六进制加换行。`HAL_SPI_TransmitReceive_DMA` 与各 `HAL_SPI_Init` 的返回值均未检查。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA2 | USART2 TX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| PA3 | USART2 RX | `GPIO_AF7_USART2`，推挽，高速，不上拉；本例只发送 |
| PA7 | SPI1 MOSI | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA6 | SPI1 MISO | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA5 | SPI1 SCK | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA4 | 软件片选 CS | 推挽输出，上拉，高速；初始高电平 |
| DMA | 发送 / 接收 | DMA2 Stream3 / Stream4，通道 3，字节对齐，`DMA_NORMAL`，优先级 HIGH，FIFO 关闭 |

SPI 模式 0，预分频 16，8 位，MSB 先行，`NSS` 软件控制，CRC 关闭，`TIMode` 关闭。`HAL_MspInit` 使能 GPIOA 与 DMA2 时钟，`HAL_SPI_MspInit` 使能 SPI1 时钟，NVIC 优先级均为 2、子优先级 0。`tx` 与 `rx` 是 `main` 的栈上数组，`tx` 固定为 `0xDE`、`0xAD`、`0xBE`、`0xEF`。

### 关键参数与调优

- DMA 句柄只在 MSP 层初始化：`main.c` 改 DMA 参数需回到 `HAL_SPI_MspInit`，不要在 `main` 里直接写寄存器。
- 片选拉高只在 `spi_done` 置位之后：把拉高提前到传输调用后会截断帧。
- FIFO 关闭时 `FIFOThreshold` 无效：要改用 FIFO 需同时打开 `FIFOMode` 并核对阈值与突发模式。
- `HAL_SPI_TransmitReceive_DMA` 返回值未检查：启动失败时 `spi_done` 永久为 0，等待循环无超时。

### 预期输出与故障排查

预期输出：`spi-dma start`，随后 `rx[0]=0xXX` 一行，再打印 `spi-dma done`，之后进入 100 ms 空闲循环。MISO 与 MOSI 直接回环时 `rx[0]` 为 `0xDE`，片选在整个等待期间保持低电平。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 等待循环永久不退出 | DMA 启动失败而返回值未检查，`spi_done` 未置位 | 检查 `HAL_SPI_TransmitReceive_DMA` 返回值并加超时退出 |
| 从设备只收到部分字节 | PA4 在传输完成前被拉高 | 按 `spi_done` 置位后再拉高复核片选时序 |
| 改 DMA 参数后无效果 | 参数写在 `main.c` 而句柄在 MSP 层初始化 | 回到 `HAL_SPI_MspInit` 修改 `dma_tx`/`dma_rx` |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 74，`arm-none-eabi-size`：text 35736，data 9，bss 1388，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 DMA 句柄归属与片选时序在真实 SPI 链路上的硬件行为。

## 深度文档（Round 75）

### 原理

本页讲单次全双工传输的时序与等待方式。`main` 先把 PA4 拉低，再调用 `HAL_SPI_TransmitReceive_DMA` 发 4 字节 `{0xDE, 0xAD, 0xBE, 0xEF}`，随后以 `HAL_Delay(10)` 轮询 `spi_done`，完成后再把 PA4 拉高；`spi_done` 由 `HAL_SPI_TxRxCpltCallback` 在 SPI1 完成时置 1。传输是全双工的：发送的同时 `rx` 缓冲被填充，`rx` 初始为全 0，只打印 `rx[0]`，其余 3 字节不输出。SPI 配置为模式 0（`SPI_POLARITY_LOW`、`SPI_PHASE_1EDGE`），MSB 先行，8 位数据，软件片选，预分频 16，时钟分频比固定。`print_hex` 把两个十六进制字符加换行直接发走，不写 NUL 终止符。等待没有超时上限：`spi_done` 不置位时主循环只会无限 `HAL_Delay(10)`，且 `spi_done` 在传输前不复位，第二次传输若复用同一标志会立即误判完成。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA5 | SPI1 SCK | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA6 | SPI1 MISO | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA7 | SPI1 MOSI | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA4 | 软件片选 CS | 推挽输出，上拉，初始置高 |
| PA2 / PA3 | USART2 TX / RX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld` |

`HAL_MspInit` 使能 GPIOA 与 DMA2 时钟，`HAL_SPI_MspInit` 使能 SPI1 时钟并把 `dma_tx`（DMA2 Stream3）与 `dma_rx`（DMA2 Stream4）挂到 `hspi->hdmatx`/`hdmarx`，均为通道 3、字节对齐、FIFO 关闭、优先级高。`SPI1_IRQHandler` 与两个 DMA 中断入口都在 `main.c` 中。串口 115200 8N1，无流控。

### 关键参数与调优

- 预分频 16 决定 SCK 频率：实际 SCK 等于 SPI1 时钟除以 16，本例无 `SystemClock_Config`，改分频前先确认 APB2 时钟。
- `spi_done` 传输前不复位：要重复传输时先清 0，再启动 DMA，否则轮询立即通过。
- 等待无超时：需要故障可见时给轮询加计数上限，超时后打印状态并释放片选。
- 只打印 `rx[0]`：回环或从机数据验证时把打印扩到全部 4 字节，`print_hex` 的换行格式不变。

### 预期输出与故障排查

预期输出：先打印 `spi-dma start`，随后打印一行 `rx[0]=0xNN`（回环时为 `DE`），最后打印 `spi-dma done`，之后每 100 ms 空转。传输只发生一次。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 程序停在轮询处 | `spi_done` 未置位，DMA 或 SPI 中断未使能 | 核对 DMA2 Stream3/4 与 SPI1 的 NVIC 使能 |
| `rx[0]` 为 `00` | 从机未响应或 MISO 未接 | 检查 PA6 与从机接线，确认片选已拉低 |
| 收到的数据整体移位 | CPOL/CPHA 与从机模式不一致 | 保持模式 0（低电平、首边沿）并核对从机配置 |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 75，`arm-none-eabi-size`：text 35736，data 9，bss 1388，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证单次全双工传输与无超时轮询在真实 SPI 链路上的硬件行为。

## 深度文档（Round 76）

### 原理

本页讲 DMA 与中断的配合方式。`HAL_SPI_TransmitReceive_DMA` 一次启动两个 DMA 流：`dma_tx`（DMA2 Stream3）把 `tx` 搬进 SPI 发送寄存器，`dma_rx`（DMA2 Stream4）把接收寄存器搬进 `rx`，两者都是通道 3、字节对齐、单突发、FIFO 关闭、普通模式、优先级高。完成信号只经 `HAL_SPI_TxRxCpltCallback` 到达，回调核对 `spi->Instance == SPI1` 后把 `spi_done` 置 1；`SPI1_IRQHandler` 与两个 DMA 中断入口都在 `main.c`，`HAL_SPI_MspInit` 只负责 DMA 句柄与 NVIC（三个中断优先级都是 2），GPIO 与 SPI 句柄都在 `main.c` 的 `spi_init` 里配置。`spi_done` 是 `volatile uint8_t`，主循环每 10 ms 轮询一次。`print_hex` 直接写 3 字节（两个十六进制字符加换行），不写 NUL 终止符。`tx`/`rx` 是 `main` 的栈数组，`rx` 预置全 0。初始化与传输的 HAL 返回值全部未检查：`HAL_SPI_Init`、`HAL_DMA_Init`、`HAL_SPI_TransmitReceive_DMA` 失败时没有错误分支，`spi_done` 永远不置位，主循环就停在轮询里。片选 PA4 是上拉推挽输出，初始化置高，传输前拉低，`spi_done` 置位后才拉高，等待期间片选一直保持低电平。

### 引脚/器件表

| 引脚 | 功能 | 配置 |
| --- | --- | --- |
| PA5 | SPI1 SCK | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA6 | SPI1 MISO | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA7 | SPI1 MOSI | `GPIO_AF5_SPI1`，推挽，高速，不上拉 |
| PA4 | 软件片选 CS | 推挽输出，上拉，初始置高 |
| PA2 / PA3 | USART2 TX / RX | `GPIO_AF7_USART2`，推挽，高速，不上拉 |
| 器件 | STM32F407 | `STM32F407xx`，`startup_stm32f407xx.s`，`stm32f407.ld`（FLASH 1 MiB / RAM 128 KiB，栈 0x400） |
| 串口 | 调试输出 | 115200 8N1，无流控 |

`HAL_MspInit` 使能 GPIOA 与 DMA2 时钟，`HAL_UART_MspInit` 只使能 USART2 与 GPIOA 时钟，UART 引脚在 `main.c` 的 `uart_init` 中配置。预分频 16 除以 SPI 内核时钟（APB2），本例不配置系统时钟，实际 SCK 随默认时钟走，改分频前先确认 APB2 频率。`CMakeLists.txt` 链接 `stm32f4xx_hal_spi.c` 与 `stm32f4xx_hal_dma.c`。

### 关键参数与调优

- 两个 DMA 流共用通道 3：这是 DMA2 对 SPI1 的固定映射，换流或换通道前先对照数据手册的请求映射表。
- 普通模式与单突发：4 字节传输用不到循环与突发，改大批量数据时 `NDTR` 由 HAL 按长度设置，无需手工编程。
- 等待无超时且片选保持低：需要故障可见时给轮询加计数上限，超时后先拉高片选再打印状态。
- `spi_done` 传输前不复位：本例只传输一次，重复传输时先清 0 再启动 DMA，否则轮询立即通过。
- 只打印 `rx[0]`：验证全双工时把打印扩到全部 4 字节，`print_hex` 的 3 字节格式不变。

### 预期输出与故障排查

预期输出：先打印 `spi-dma start`，随后打印一行 `rx[0]=0xNN`（回环时为 `DE`），最后打印 `spi-dma done`，之后每 100 ms 空转。传输只发生一次，`rx` 其余 3 字节不输出。

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 程序停在轮询处且片选保持低 | 初始化或传输调用失败，返回值未检查 | 检查 `HAL_SPI_Init` 与 `HAL_SPI_TransmitReceive_DMA` 的返回值 |
| `rx[0]` 为 `00` | 从机未响应或 MISO 未接 | 检查 PA6 与从机接线，确认片选已拉低 |
| 收到的数据整体移位 | CPOL/CPHA 与从机模式不一致 | 保持模式 0（低电平、首边沿）并核对从机配置 |
| 改 DMA 参数后无效果 | 参数写在 `main.c` 而句柄在 MSP 层初始化 | 回到 `HAL_SPI_MspInit` 修改 `dma_tx`/`dma_rx` |
| 串口无输出 | 波特率不是 115200，或 TX 接错引脚 | 按引脚表核对 PA2 与 115200 8N1 |

构建 VERIFIED（Round 76，`arm-none-eabi-size`：text 35736，data 9，bss 1388，0 警告）。
硬件行为 INCONCLUSIVE：未烧录、未验证 DMA 双流与中断完成链在真实 SPI 链路上的硬件行为。
