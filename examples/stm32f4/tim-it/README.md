# tim-it — STM32F407 timer interrupt period/count

## 目的

Count TIM3 update interrupts at a 1 ms period and report the
interrupt count, the report delta, and the elapsed time over
USART2. Distinct from `tim` and `timer`, which use TIM2 at 1 s.

## 原理

TIM3 is clocked at 84 MHz; prescaler 83 gives a 1 MHz tick, and
period 999 gives a 1 ms update interrupt. `HAL_TIM_Base_Start_IT`
enables the interrupt, `TIM3_IRQHandler` calls `HAL_TIM_IRQHandler`,
and `HAL_TIM_PeriodElapsedCallback` increments `interrupt_count`.
Every 100 interrupts (nominally 100 ms) the firmware prints
`period_ms=1`, `interrupts=`, `report_delta_ms=` and
`elapsed_ms=` (from `HAL_GetTick`). Independent rewrite of the
local Hardware/Timer direction; no external hardware is needed.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| TIM3 | No GPIO pin (internal counter) | Interrupt only |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `tim-it ready` and then, every 100
interrupts, `interrupts=NNNNNN`, `report_delta_ms=NNNNNN` and
`elapsed_ms=NNNNNN`.

## 构建

```sh
cmake -S examples/stm32f4/tim-it -B build/tim-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/tim-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify by
observing the 100 ms report cadence on USART2 (PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 31). Hardware INCONCLUSIVE — on-board timer
interrupt behavior was not flashed or observed.

## 深度文档（Round 46）

### 原理

`tim-it` 是 TIM3 基础定时器中断演示：TIM3 时钟 84 MHz，
预分频 83 得到 1 MHz 计数，周期 999 使每 1 ms 产生一次
更新中断，`TIM3_IRQHandler` 转发给 `HAL_TIM_IRQHandler`，
`HAL_TIM_PeriodElapsedCallback` 累计 `interrupt_count`，每满
100 次中断（约 100 ms）通过 USART2 报告一次 `interrupts`、
`report_delta_ms`（两次报告间隔）与 `elapsed_ms`（自启动以来）。
主循环只做 `HAL_Delay(100)` 空转，计数完全由中断驱动。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | 无 | 纯定时器中断 + 串口报告 |

定时器参数：`TIM3`、`Prescaler = 83`、`Period = 999`、
`TIM_COUNTERMODE_UP`、`TIM_CLOCKDIVISION_DIV1`，
`HAL_NVIC_SetPriority(TIM3_IRQn, 2U, 0U)`。

### 关键参数与调优

- 1 ms 中断频率：`interrupt_count % 100 == 0` 的门槛决定报告
  频率 10 Hz；改门槛为 1000 则报告频率降为 1 Hz，`report_delta_ms`
  应接近 1000。计数用 `volatile uint32_t`，中断与主循环共享。
- `HAL_GetTick()` 与中断计数是两套时钟：`elapsed_ms` 来自
  SysTick 的毫秒计数，`interrupt_count` 来自 TIM3；两者都应
  约 1:1 对应，偏差反映中断丢失或 SysTick 漂移。
- 回调内阻塞打印：每 100 ms 一次的 USART2 输出耗时远小于
  1 ms 中断周期，不会干扰计数；若报告频率提高到每 10 次，
  打印耗时会开始占用中断时间并导致计数跳变。
- `start_tick` 与 `last_report_tick` 在 `tim_init` 里初始化：
  报告的 `elapsed_ms` 从定时器启动起算，与 `tim-it ready`
  banner 的先后顺序无关。

### 预期输出与故障排查

预期输出：`tim-it ready` 后每约 100 ms 打印一组
`period_ms=1 interrupts=...` / `report_delta_ms=...` /
`elapsed_ms=...`，`interrupts` 每轮增加 100，`report_delta_ms`
约 100。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 无任何报告 | TIM3 中断未使能 | 检查 `HAL_TIM_Base_Start_IT` 与 NVIC |
| `interrupts` 不增 | 回调未进入 | 确认 `TIM3_IRQHandler` 转发 HAL |
| `report_delta_ms` 偏大 | 中断丢失或打印阻塞 | 降低报告频率，检查回调耗时 |
| 计数与 elapsed 不一致 | SysTick 与 TIM3 时钟源不同 | 核对时钟树配置 |
| 报告频率不对 | 门槛值改动 | 确认 `% 100U` 门槛 |

硬件行为 INCONCLUSIVE：未烧录、未在真实板上验证中断频率。
