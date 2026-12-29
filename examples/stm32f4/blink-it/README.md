# blink-it — STM32F407 timer-interrupt blink

## 目的

Toggle the on-board LED on PA5 every 250 ms using a TIM2 update
interrupt, reporting the toggle count and elapsed time over USART2.
Distinct from `blink`, which uses a `HAL_Delay` loop with no UART.

## 原理

PA5 is a push-pull GPIO output. TIM2 runs at 84 MHz; prescaler 83
gives a 1 MHz tick, and period 249999 gives a 250 ms update
interrupt. `HAL_TIM_Base_Start_IT` enables the interrupt,
`TIM2_IRQHandler` calls `HAL_TIM_IRQHandler`, and
`HAL_TIM_PeriodElapsedCallback` toggles PA5 and prints `blink=`
and `elapsed_ms=` (from `HAL_GetTick`). Independent rewrite of the
local lesson-01 (base) direction, ported from bare-metal F103
thinking to F4 HAL. No external hardware is needed.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| LED | PA5 | On-board LED only |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, the LED toggles every 250 ms and UART prints
`blink-it ready`, then `blink=NNNNNN` and `elapsed_ms=NNNNNN`
per toggle.

## 构建

```sh
cmake -S examples/stm32f4/blink-it -B build/blink-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/blink-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify the LED
cadence and the UART reports on USART2 (PA2/PA3, 115200 8N1).

## 状态

Build VERIFIED (Round 32). Hardware INCONCLUSIVE — on-board LED
availability was not confirmed and flashing was not run.

## 深度文档（Round 46）

### 原理

`blink-it` 是 TIM2 定时器中断翻转 LED：TIM2 时钟 84 MHz，
预分频 83 得到 1 MHz 计数，周期 249999 使每 250 ms 产生一次
更新中断，`HAL_TIM_PeriodElapsedCallback` 里翻转 PA5 并打印
`blink=`（翻转次数）与 `elapsed_ms=`（自启动以来毫秒数）。
主循环只做 `HAL_Delay(100)` 空转，LED 频率完全由中断决定，
与阻塞式 `blink` 的 `HAL_Delay(500)` 循环形成对照。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| LED | PA5 | `GPIO_MODE_OUTPUT_PP`，`GPIO_SPEED_FREQ_LOW` |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | 板载 LED / 外接 LED | PA5 高电平点亮时按低速输出配置 |

定时器参数：`TIM2`、`Prescaler = 83`、`Period = 249999`、
`TIM_COUNTERMODE_UP`，`HAL_NVIC_SetPriority(TIM2_IRQn, 2U, 0U)`。

### 关键参数与调优

- 250 ms 周期：`blink=` 每 250 ms 增加 1，LED 闪烁频率 2 Hz；
  改 `Period` 为 99999 则变为 100 ms（5 Hz），`elapsed_ms`
  与计数应保持 250:1 的比例关系。
- `HAL_GPIO_TogglePin` 在中断回调里执行：翻转动作本身是
  一次寄存器读写，不阻塞；打印 `blink=` 与 `elapsed_ms=` 是
  阻塞发送，但 250 ms 周期足够宽松。
- `toggle_count` 与 `start_tick` 都是 `volatile`：中断回调
  写入、主循环不读，但 `volatile` 保证编译器不缓存计数。
- LED 输出速度设为 `GPIO_SPEED_FREQ_LOW`：翻转频率只有 2 Hz，
  低速输出足够且功耗更低；高速翻转场景应改 `HIGH`。

### 预期输出与故障排查

预期输出：`blink-it ready` 后 PA5 每 250 ms 翻转一次，USART2
每 250 ms 打印 `blink=` 与 `elapsed_ms=`，`blink=` 递增。
故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| LED 不闪 | TIM2 中断未使能 | 检查 `HAL_TIM_Base_Start_IT` 与 NVIC |
| LED 频率不对 | 预分频/周期错误 | 确认 Prescaler 83、Period 249999 |
| 无串口报告 | 回调未进入 | 确认 `TIM2_IRQHandler` 转发 HAL |
| LED 恒亮/恒灭 | PA5 配置错误 | 检查 `led_init` 输出模式 |
| 计数与 elapsed 不符 | 时钟源配置问题 | 核对 TIM2 时钟与 SysTick |

硬件行为 INCONCLUSIVE：未烧录、未在真实板上验证 LED 频率。
