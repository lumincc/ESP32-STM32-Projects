# ws0010 — STM32F407 WS0010/RS0010 16x2 character OLED

## 目的

Drive a WS0010/RS0010 16x2 character OLED in 4-bit mode,
showing two text lines, with R/W disabled (write-only).

## 原理

D4–D7, RS, and E are push-pull GPIO outputs. Each byte is
sent as two nibbles with an E pulse; RS low selects commands,
RS high selects data. Initialization issues the 0x03 reset
sequence, then 0x28 (4-bit, 2 lines, 5x7), 0x0C (display
on), 0x06 (increment entry), and 0x01 (clear). Line 1
(`WS0010 OLED!`) and line 2 (`16x2 4-bit OK`) are written
at addresses 0x80 and 0xC0. Status prints over USART2
(PA2/PA3, 115200 8N1). Independent rewrite; reference
SimpleMethod/STM32-OLED (MIT) — pins were rechecked against
this board's UART assignments.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| OLED RS | PC0 | Command/data select |
| OLED E | PC1 | Enable strobe |
| OLED D7 | PA0 | Data bus |
| OLED D6 | PA1 | Data bus |
| OLED D5 | PA4 | Data bus |
| OLED D4 | PB0 | Data bus |
| OLED R/W | GND (disabled) | Write-only |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, the OLED shows `WS0010 OLED!` on line 1 and
`16x2 4-bit OK` on line 2, and UART prints `ws0010 ready`.

## 构建

```sh
cmake -S examples/stm32f4/ws0010 -B build/ws0010 \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/ws0010
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify with a
WS0010/RS0010 16x2 OLED wired as above.

## 状态

Build VERIFIED (Round 31). Hardware INCONCLUSIVE — WS0010/RS0010
OLED availability was not confirmed and flashing/display were
not run.

## 深度文档（Round 46）

### 原理

`ws0010` 用 4 位并行方式驱动 WS0010/RS0010 字符 OLED：RS 区分
命令与数据，E 脉冲锁存每个半字节，数据线 D4–D7 每次传输高/低
半字节，`oled_byte` 把一个字节拆成两次 `oled_nibble`。初始化先
以 8 位模式发送 `0x03` 三次再发 `0x02` 切到 4 位模式，然后设置
`0x28`（4 位、2 行、5×7 点阵）、`0x0C`（显示开、光标关）、
`0x06`（写后地址递增）、`0x01`（清屏）。写字符串前用 `0x80` /
`0xC0` 设定行首地址，分别显示 `WS0010 OLED!` 与 `16x2 4-bit OK`。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| RS | PC0 | `GPIO_MODE_OUTPUT_PP`，区分命令/数据 |
| E | PC1 | `GPIO_MODE_OUTPUT_PP`，高脉冲锁存 |
| D7 | PA0 | 高半字节 bit3 |
| D6 | PA1 | 高半字节 bit2 |
| D5 | PA4 | 高半字节 bit1 |
| D4 | PB0 | 高半字节 bit0 |
| R/W | 接地 | 只写模式 |
| 器件 | WS0010/RS0010 字符 OLED | 16×2，HD44780 兼容 |

### 关键参数与调优

- E 脉冲宽度由 `HAL_Delay(1)` 上升沿与下降沿各 1 ms 控制；
  WS0010 要求 E 高电平至少约 450 ns，1 ms 绰绰有余，但也使
  每个半字节耗时约 2 ms，刷新整屏约需几十毫秒。
- 命令后 `oled_command` 固定延时 2 ms，清屏后 `oled_init` 再
  等 5 ms；清屏与复位是 HD44780 的慢操作，延时不足会丢命令。
- 初始化的 `0x03` ×3 + `0x02` 序列是 8 位→4 位切换的标准
  复位序列，中间各等 5 ms；跳过任何一步都可能让模块停留在
  8 位模式，随后的 4 位传输全部错位。
- 数据线全部 `GPIO_NOPULL` 输出：模块内部无上拉，空闲电平
  由 `oled_gpio_init` 显式拉低，避免上电时随机写入。

### 预期输出与故障排查

预期输出：上电后 OLED 第一行显示 `WS0010 OLED!`，第二行显示
`16x2 4-bit OK`，USART2 打印 `ws0010 ready`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 屏幕全空 | 初始化序列未完成或对比度未调 | 检查 0x03×3+0x02 序列与延时 |
| 显示错位/乱码 | 半字节顺序或 E 脉冲问题 | 确认高半字节先发，E 脉冲完整 |
| 只显示一行 | 行地址命令错误 | 确认 `0x80` 与 `0xC0` 设定 |
| 字符重叠 | 入口模式未设 0x06 | 检查 `oled_command(0x06U)` |
| 无任何反应 | R/W 未接地或电源问题 | 确认 R/W 接地与模块供电 |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 WS0010 验证显示。
