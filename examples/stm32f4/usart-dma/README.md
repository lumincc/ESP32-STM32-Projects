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
