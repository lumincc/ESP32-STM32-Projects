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
