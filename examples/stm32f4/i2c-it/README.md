# i2c-it — STM32F407 I2C transfer with interrupt

## 目的

Scan I2C addresses 0x20–0x7F with interrupt-driven
`HAL_I2C_Master_Transmit_IT` and report found devices over
UART, using no external hardware.

## 原理

I2C1 (PA6 SCL, PA7 SDA, `GPIO_AF4_I2C1`) runs at 100 kHz,
7-bit addressing. Each address gets an interrupt transmit of
one byte; `I2C1_EV_IRQHandler` and `I2C1_ER_IRQHandler`
route to `HAL_I2C_EV_IRQHandler`/`HAL_I2C_ER_IRQHandler`,
and `HAL_I2C_MasterTxCpltCallback` sets a completion flag
the scan waits on. A blocking `HAL_I2C_IsDeviceReady`
confirms the device before reporting it. Results print over
USART2 (PA2/PA3, 115200 8N1). Independent rewrite; reference
the local STM32 tutorial archive Hardware direction.

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| I2C1 SCL | PA6 | No external device needed |
| I2C1 SDA | PA7 | No external device needed |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `i2c-it ready`, then `found 0xXX`
for each responding address, or `none`, then `done`.

## 构建

```sh
cmake -S examples/stm32f4/i2c-it -B build/i2c-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/i2c-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify the
scan output on USART2.

## 状态

Build VERIFIED (Round 29). Hardware INCONCLUSIVE — on-board I2C
behavior was not flashed or observed.

## 深度文档（Round 45）

### 原理

`i2c-it` 是 I2C1 中断总线扫描：从 0x20 到 0x7F 逐地址发送
1 字节 `HAL_I2C_Master_Transmit_IT`，`I2C1_EV_IRQHandler` /
`I2C1_ER_IRQHandler` 分别处理事件与错误中断，`HAL_I2C_MasterTxCpltCallback`
把 `i2c_done` 置 1；主循环以 10 ms 步长最多等待 50 次，超时则
判定该地址无响应。完成后再用 `HAL_I2C_IsDeviceReady` 二次确认，
确认后打印 `found 0x..`。扫描结束打印 `done`，无任何设备时打印
`none`。与阻塞式 `i2c` 相比，等待期间 CPU 不忙等 I2C 状态，
但扫描逻辑仍是单线程顺序推进。

### 引脚/器件表

| 信号 | STM32F407 引脚 | 备注 |
| --- | --- | --- |
| I2C1 SCL | PA6 (`GPIO_AF4_I2C1`) | `GPIO_MODE_AF_PP`，`GPIO_PULLUP` |
| I2C1 SDA | PA7 (`GPIO_AF4_I2C1`) | 同上 |
| USART2 TX | PA2 (`GPIO_AF7_USART2`) | 115200 8N1 输出 |
| USART2 RX | PA3 (`GPIO_AF7_USART2`) | 预留，程序不接收 |
| 器件 | 任意 I2C 设备 | 扫描范围 0x20–0x7F |

I2C 参数：100 kHz、`I2C_ADDRESSINGMODE_7BIT`、`I2C_DUTYCYCLE_2`，
`I2C1_EV_IRQn` 与 `I2C1_ER_IRQn` 均设优先级 2 并使能。注意 F4
的 I2C 中断分事件/错误两个 IRQ，`I2C1_IRQn` 不存在。

### 关键参数与调优

- 扫描范围 0x20–0x7F：避开保留地址段（0x00–0x07、0x78–0x7F）；
  需要覆盖全部 7 位地址时改范围并接受保留段的误报风险。
- 超时 50 × 10 ms = 500 ms/地址：空地址的 NACK 很快返回，
  500 ms 上限只在总线卡死时生效；96 个地址全空时扫描约
  数秒。缩短等待可加快扫描，但可能漏掉慢速器件。
- 二次确认 `HAL_I2C_IsDeviceReady(..., 1U, 10U)`：过滤掉
  “发送完成但无 ACK” 的假阳性；若只看 `i2c_done`，某些
  NACK 场景也会被误报为 found。
- `i2c_done` 每次发送前清零：中断与主循环共享的 `volatile`
  标志，必须在发起传输前复位，否则上一地址的完成标志会
  让当前地址立刻“成功”。
- 错误中断 `I2C1_ER_IRQHandler` 只转发给 HAL，`HAL_I2C_ErrorCallback`
  未重写：错误时 `i2c_done` 保持 0，主循环靠超时退出；
  扩展时应在错误回调里置位标志以快速失败。

### 预期输出与故障排查

预期输出：`i2c-it ready`，每个被确认的设备打印一行
`found 0x..`，最后 `done`；无设备时打印 `none`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 只打印 `none` | 无设备或上拉不足 | 检查 PA6/PA7 接线与上拉电阻 |
| 漏报已知设备 | 等待超时过短 | 增大 50 次等待上限 |
| 误报地址 | 只看 `i2c_done` 未二次确认 | 确认 `IsDeviceReady` 检查 |
| 扫描卡死 | 总线被从设备拉低 | 复位 I2C、检查 SDA/SCL 是否悬空 |
| 全部地址 found | 地址移位错误 | 确认发送 `(addr << 1)` 为 8 位地址 |

硬件行为 INCONCLUSIVE：未烧录、未在真实总线上验证扫描结果。
