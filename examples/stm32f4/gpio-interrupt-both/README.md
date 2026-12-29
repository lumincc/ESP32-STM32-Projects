# gpio-interrupt-both — STM32F407 both-edge GPIO interrupt

## 目的

Handle GPIO interrupts on PA0 on both rising and falling edges,
counting each edge type separately with a 20 ms debounce, and
reporting over USART2. Distinct from `gpio-interrupt`, which
handles falling edges only.

## 原理

PA0 is a pull-up GPIO input wired to a button (or jumper) to GND.
EXTI line 0 is configured with `EXTI_TRIGGER_RISING_FALLING`,
`HAL_EXTI_GetHandle`/`HAL_EXTI_SetConfigLine` and
`HAL_EXTI_RegisterCallback`. `EXTI0_IRQHandler` calls
`HAL_EXTI_IRQHandler`; the callback reads the pin level to
classify the edge, drops edges within 20 ms of the previous
accepted edge, and prints `rising=`/`falling=` plus running
totals over USART2 (PA2/PA3, 115200 8N1). Independent rewrite
of the local Hardware direction, ported from bare-metal F103
thinking to F4 HAL. No external hardware is needed beyond a
button or jumper on PA0.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| Button / jumper | PA0 (pull-up) | Falling and rising edges |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `gpio-interrupt-both ready`, then
per accepted edge: `rising=` or `falling=` with the total edge
count, followed by `rising_total=` and `falling_total=`.

## 构建

```sh
cmake -S examples/stm32f4/gpio-interrupt-both -B build/gpio-interrupt-both \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/gpio-interrupt-both
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
toggling PA0 and observing rising/falling reports on USART2
(PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 32). Hardware INCONCLUSIVE — on-board GPIO
availability was not confirmed and flashing was not run.

## 深度文档（Round 46）

### 原理

`gpio-interrupt-both` 用 EXTI0 同时捕获 PA0 的上升沿与下降沿：
PA0 配为上拉输入，`EXTI_TRIGGER_RISING_FALLING` 使两个边沿都
触发中断，`EXTI0_IRQHandler` 转发给 `HAL_EXTI_IRQHandler`，
`exti_pending_callback` 用 `HAL_GetTick()` 做 20 ms 软件去抖——
距上次有效边沿不足 20 ms 的中断直接返回；通过去抖后按当前
引脚电平区分上升沿（高）与下降沿（低），分别累计
`rising_count` / `falling_count` 并打印。主循环只做空转，
计数完全由中断驱动。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| 输入/按键 | PA0 | `GPIO_MODE_INPUT`，`GPIO_PULLUP` |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | 按键 / 信号源 | 按下接地、上拉释放为高 |

EXTI 参数：`EXTI_LINE_0`、`EXTI_MODE_INTERRUPT`、
`EXTI_TRIGGER_RISING_FALLING`、`EXTI_GPIOA`，
`HAL_NVIC_SetPriority(EXTI0_IRQn, 2U, 0U)`。

### 关键参数与调优

- 20 ms 去抖：`last_edge_tick` 记录上次通过去抖的时刻，
  抖动脉冲在 20 ms 窗口内被忽略；机械按键抖动通常在
  5–20 ms，窗口过短会漏报抖动、过长会吞掉快速连续按键。
- 边沿判定用当前电平而非中断标志：`HAL_GPIO_ReadPin` 读到
  高即计为上升沿。极快信号下电平可能已翻转两次，判定会
  偏向后到的电平；精密计数应改用 EXTI pending 标志或
  输入捕获。
- `last_edge_tick` 在 `button_init` 里初始化为当前 tick：
  上电后 20 ms 内的首个边沿会被去抖丢弃，避免上电噪声
  误报。
- 打印在中断回调里阻塞发送：每次有效边沿打印 4 行，115200
  下约 1 ms；高频信号下打印会成为瓶颈，应改为标志 + 主循环
  打印。

### 预期输出与故障排查

预期输出：`gpio-interrupt-both ready` 后，每次有效边沿打印
`rising=` 或 `falling=`（累计总数）以及 `rising_total=` /
`falling_total=`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 无任何报告 | EXTI 未使能或引脚配置错 | 检查 `HAL_EXTI_SetConfigLine` 与 NVIC |
| 计数翻倍 | 去抖窗口过短 | 增大 20 ms 去抖阈值 |
| 按键无响应 | 上拉/接地接线问题 | 确认 PA0 上拉且按下接地 |
| 只报一种边沿 | 触发模式配置错误 | 确认 `EXTI_TRIGGER_RISING_FALLING` |
| 计数跳变 | 中断回调打印阻塞 | 改为标志 + 主循环打印 |

硬件行为 INCONCLUSIVE：未烧录、未在真实按键上验证去抖效果。
