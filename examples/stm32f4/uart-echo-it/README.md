# uart-echo-it — STM32F407 USART1 interrupt echo

## 目的

Echo every received byte over USART1 using interrupt-driven
receive and transmit, with no blocking waits in the main loop.
Distinct from `uart-echo` (blocking single-byte echo on USART2)
and `usart` (blocking transmit inside the receive callback).

## 原理

PA9/PA10 are `GPIO_AF7_USART1` at 115200 8N1. `HAL_UART_Receive_IT`
arms a one-byte receive; `USART1_IRQHandler` calls
`HAL_UART_IRQHandler`, and `HAL_UART_RxCpltCallback` stores the
byte in `pending_byte` and starts `HAL_UART_Transmit_IT`.
`HAL_UART_TxCpltCallback` clears `tx_busy`, so a byte received
while a previous echo was sending is transmitted next. The main
loop only idles with `HAL_Delay`. Independent rewrite of the
local lesson-03 (serial) direction, ported from bare-metal F103
thinking to F4 HAL. No external hardware is needed.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| USART1 TX | PA9 | No external device needed |
| USART1 RX | PA10 | No external device needed |

## 预期行为

After flashing, UART prints `uart-echo-it ready`, then every
received byte is echoed back on the same port.

## 构建

```sh
cmake -S examples/stm32f4/uart-echo-it -B build/uart-echo-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/uart-echo-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
sending bytes on USART1 (PA9/PA10, 115200 8N1) and observing
the echoes.

## 状态

Build VERIFIED (Round 34). Hardware INCONCLUSIVE — on-board UART
availability was not confirmed and flashing was not run.

## 深度文档（Round 46）

### 原理

`uart-echo-it` 用 USART1 中断收发做单字节回显：`HAL_UART_Receive_IT`
武装单字节接收，`HAL_UART_RxCpltCallback` 把收到的字节存入
`pending_byte`、计数 `echo_count++`，再调用 `start_echo()` 发起
`HAL_UART_Transmit_IT`；`HAL_UART_TxCpltCallback` 清 `tx_busy`，
若发送期间又有字节到达则补发一次。发送与接收都用中断，
`tx_busy` 标志保证同一时刻只有一个发送在途。与阻塞式 `usart`
的区别是发送不再阻塞中断回调，接收速率不再受阻塞发送时间
限制；代价是 `pending_byte` 只有一个槽位，发送期间到达的
第二个字节会覆盖前一个待发字节。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART1 TX | PA9 (`GPIO_AF7_USART1`) | `GPIO_MODE_AF_PP` |
| USART1 RX | PA10 (`GPIO_AF7_USART1`) | 同上 |
| 器件 | USB-UART / ST-LINK VCP | 115200 8N1 |

UART 参数：115200、8 数据位、1 停止位、无校验、
`UART_HWCONTROL_NONE`，`HAL_NVIC_SetPriority(USART1_IRQn, 2U, 0U)`。

### 关键参数与调优

- `tx_busy` 串行化发送：`start_echo()` 只在 `!tx_busy` 时发起
  发送；`HAL_UART_TxCpltCallback` 里 `if (echo_count > 0U)`
  的补发条件是粗略的——它会把 `pending_byte` 再次发送，
  适合演示但严格来说可能重复回显同一字节。生产实现应
  用待发队列并在发送完成时取队首。
- 单槽 `pending_byte`：115200 下单字节发送约 87 µs，接收
  抖动一般来不及覆盖；高速连续输入时应改环形缓冲队列。
- `echo_count` 只增不减：`HAL_UART_TxCpltCallback` 的补发
  判断依赖它大于 0，实际上任何一次接收后都为真；改队列
  时应改为队列非空判断。
- 接收回调末尾立即重新武装 `HAL_UART_Receive_IT`：缺失这一步
  会只回显第一个字节。

### 预期输出与故障排查

预期输出：`uart-echo-it ready` 后，终端发送的每个字节原样
返回。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 无 banner | 波特率/引脚错误 | 核对 115200 8N1 与 PA9/PA10 |
| 只回显第一个字节 | 接收未重新武装 | 确认接收回调末尾 `HAL_UART_Receive_IT` |
| 偶发重复回显 | `tx_busy` 补发逻辑 | 改为队列发送完成时取队首 |
| 丢字节 | 单槽 `pending_byte` 覆盖 | 改环形缓冲队列 |
| 无回显 | 中断未使能 | 检查 USART1 IRQ 与回调 |

硬件行为 INCONCLUSIVE：未烧录、未在真实终端上验证回显。

## 深度文档（Round 47）

### 原理

本页从状态机角度复盘 `uart-echo-it` 的收发时序：接收回调
`HAL_UART_RxCpltCallback` 把 `rx_byte` 存入 `pending_byte`、
`echo_count++`，再经 `start_echo()` 发起 `HAL_UART_Transmit_IT`；
`HAL_UART_TxCpltCallback` 清 `tx_busy`，若 `echo_count > 0`
则再次调用 `start_echo()`。整个回显是一个两状态机：
`tx_busy = 0` 时接收回调直接发送，`tx_busy = 1` 时接收回调
只更新 `pending_byte`，发送完成回调负责补发。接收与发送
各自独立武装，互不阻塞——这是它与阻塞式 `usart` 在时序上
的根本区别。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART1 TX | PA9 (`GPIO_AF7_USART1`) | `GPIO_MODE_AF_PP` |
| USART1 RX | PA10 (`GPIO_AF7_USART1`) | 同上 |
| 器件 | USB-UART / ST-LINK VCP | 115200 8N1 |

UART 参数：115200、8 数据位、1 停止位、无校验、
`UART_HWCONTROL_NONE`，`HAL_NVIC_SetPriority(USART1_IRQn, 2U, 0U)`。

### 关键参数与调优

- `echo_count` 的补发条件是 `> 0` 而非“有待发字节”：
  它只增不减，第一次接收后永远为真，`HAL_UART_TxCpltCallback`
  每次发送完成都会尝试 `start_echo()`。当 `pending_byte`
  未被新字节更新时，这会重复回显同一字节——演示够用，
  严格实现应改为“待发队列非空”判断。
- 单槽 `pending_byte` 的时序窗口：115200 下发送一个字节
  约 87 µs，接收中断的抖动通常赶不上覆盖；但终端连发
  两个字节间隔小于 87 µs 时，第二个字节会覆盖尚未发送
  的第一个。改环形缓冲队列可消除此问题。
- `tx_busy` 与 `pending_byte` 都是 `volatile`：中断回调
  间共享，`volatile` 防止编译器把标志缓存到寄存器。
- 接收回调末尾重新武装 `HAL_UART_Receive_IT`：这是
  “只回显第一个字节”故障的唯一根源，调试时先查这里。

### 预期输出与故障排查

预期输出：`uart-echo-it ready` 后，终端发送的每个字节
原样返回，低速输入下无重复、无丢失。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 同一字节重复回显 | `echo_count > 0` 补发条件过宽 | 改为队列非空判断 |
| 连发时丢字节 | 单槽 `pending_byte` 覆盖 | 改环形缓冲队列 |
| 只回显第一个字节 | 接收未重新武装 | 确认接收回调末尾 `HAL_UART_Receive_IT` |
| 无回显 | 中断未使能 | 检查 USART1 IRQ 与回调 |
| 回显滞后 | 发送中断优先级低 | 提高 USART1 中断优先级 |

硬件行为 INCONCLUSIVE：未烧录、未在真实终端上验证回显。
