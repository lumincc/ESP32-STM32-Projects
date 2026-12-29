# usart — STM32F407 USART echo with interrupt

## 目的

Echo every received byte back over USART2 using interrupt-driven
receive, reporting readiness at startup.

## 原理

USART2 (PA2/PA3, `GPIO_AF7_USART2`, 115200 8N1) starts an
interrupt receive with `HAL_UART_Receive_IT`. Each byte routes
through `USART2_IRQHandler` to `HAL_UART_IRQHandler`, and
`HAL_UART_RxCpltCallback` transmits the byte back and re-arms
the receive. No external hardware is needed. Independent
rewrite; reference the local STM32 tutorial archive lesson 03
(串口) and Hardware/USART direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `usart ready`, then every byte sent
on PA3 is echoed back on PA2.

## 构建

```sh
cmake -S examples/stm32f4/usart -B build/usart \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/usart
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
sending bytes on USART2 and checking the echo.

## 状态

Build VERIFIED (Round 27). Hardware INCONCLUSIVE — on-board
USART behavior was not flashed or observed.

## 深度文档（Round 45）

### 原理

`usart` 是 USART2 的中断回显最小实现：PA2 发送、PA3 接收，115200 8N1。
`HAL_UART_Receive_IT` 在启动时武装一次，`USART2_IRQHandler` 把字节
交给 `HAL_UART_RxCpltCallback`，回调里先把收到的字节阻塞回传，再重新
武装下一次单字节接收。主循环只做 `HAL_Delay(100)` 空转，接收与回显
完全由中断驱动；这与阻塞式 `uart-echo` 形成对照：接收不占用 CPU，
但回显路径仍是阻塞 `HAL_UART_Transmit`，且一次只处理一个字节，
回显速率受中断延迟与阻塞发送时间限制。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | `GPIO_MODE_AF_PP`，`GPIO_SPEED_FREQ_HIGH` |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 同上，`GPIO_NOPULL` |
| 调试终端 | USB-UART / ST-LINK VCP | 115200 8N1 |

器件：无外部器件，纯 UART 回显。`HAL_NVIC_SetPriority(USART2_IRQn, 2U, 0U)`
把 USART2 中断设为优先级 2；回调内 `if (uart->Instance != USART2) return;`
守卫防止其它 UART 的回调误触发本例逻辑。

### 关键参数与调优

- 波特率 115200、8 数据位、1 停止位、无校验、`UART_HWCONTROL_NONE`，
  与 `uart_handle.Init` 字段一致；终端参数不一致时表现为乱码或无回显。
- 接收长度固定为 1 字节：回显延迟最小，适合逐字节交互；批量传输
  应改用更大的接收缓冲或 DMA（见 `usart-dma`）。
- `HAL_UART_Transmit(..., HAL_MAX_DELAY)` 在中断回调里阻塞发送：发送
  期间 CPU 不响应其它中断。若要提高吞吐，把发送也改为
  `HAL_UART_Transmit_IT` 并用 `tx_busy` 标志串行化（见 `uart-echo-it`）。
- `rx_byte` 是 `volatile uint8_t`，在中断与主上下文间共享；当前实现
  只在回调里读写，无竞态，但扩展为缓冲队列时必须保持 `volatile`
  并用环形缓冲解耦收发速率。

### 预期输出与故障排查

预期输出：上电打印 `usart ready`，随后终端发送的每个字节原样返回。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 无 `usart ready` | 终端波特率/引脚接错 | 核对 115200 8N1 与 PA2/PA3 接线 |
| 有 banner 但无回显 | RX 引脚接错或中断未使能 | 检查 PA3、NVIC 使能与 `USART2_IRQHandler` |
| 回显滞后/丢字节 | 阻塞发送占用中断 | 改为发送中断或 DMA，增大接收缓冲 |
| 乱码 | 波特率或停止位不一致 | 统一终端与 `uart_handle.Init` 参数 |
| 发送后无响应且卡死 | 回调未重新武装接收 | 确认每次回调末尾调用 `HAL_UART_Receive_IT` |

硬件行为 INCONCLUSIVE：未烧录、未在真实终端上验证回显。
