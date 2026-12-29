# spi-it — STM32F407 SPI transfer with interrupt

## 目的

Run an SPI1 transmit/receive transfer with `HAL_SPI_TransmitReceive_IT`
and report the first received byte over UART, using no external
hardware.

## 原理

SPI1 (PA7 MOSI, PA6 MISO, PA5 SCK, `GPIO_AF5_SPI1`) runs
CPOL=0, CPHA=1, prescaler 16, software CS PA4. The transfer
starts with `HAL_SPI_TransmitReceive_IT`; `SPI1_IRQHandler`
routes to `HAL_SPI_IRQHandler`, and `HAL_SPI_TxRxCpltCallback`
sets a completion flag the main loop waits on. Results print
over USART2 (PA2/PA3, 115200 8N1). Independent rewrite;
reference the local STM32 tutorial archive Hardware direction
(F103 bare-metal to F4 HAL porting approach).

## 接线

| Signal | Default pin | Configurable |
| --- | --- | --- |
| SPI1 MOSI | PA7 | No external device needed |
| SPI1 MISO | PA6 | No external device needed |
| SPI1 SCK | PA5 | No external device needed |
| SPI1 CS (software) | PA4 | No external device needed |
| USART2 TX | PA2 | No external device needed |
| USART2 RX | PA3 | No external device needed |

## 预期行为

After flashing, UART prints `spi-it ready`, then `rx0=0xXX`
and `done`. The received byte depends on the bus idle state
when no slave is attached.

## 构建

```sh
cmake -S examples/stm32f4/spi-it -B build/spi-it \
  -DCMAKE_TOOLCHAIN_FILE="$(pwd)/examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake" \
  -DSTM32_HAL_PATH="$HOME/stm32-hal/STM32CubeF4"
cmake --build build/spi-it
```

`STM32_HAL_PATH` is a local STM32CubeF4 checkout (outside the repo);
the HAL driver and CMSIS device submodules must be initialized.

## 烧录与验证

Flashing and reset are performed by the operator. Do not flash from
this lane. Use `openocd` once a board is attached. Verify that
`rx0` prints after the interrupt completes.

## 状态

Build VERIFIED (Round 29). Hardware INCONCLUSIVE — on-board SPI
behavior was not flashed or observed.

## 深度文档（Round 45）

### 原理

`spi-it` 是 SPI1 中断收发演示：软件片选 PA4 拉低后调用
`HAL_SPI_TransmitReceive_IT` 发送 4 字节 `{0xDE, 0xAD, 0xBE, 0xEF}`
并同时接收，`SPI1_IRQHandler` 把完成事件交给
`HAL_SPI_TxRxCpltCallback`，回调把 `spi_done` 置 1，主循环轮询
`while (!spi_done) HAL_Delay(10);` 等待后拉高片选并打印 `rx0=`。
它与阻塞式 `spi` 的区别是传输期间 CPU 不忙等 SPI 状态，等待
逻辑退化为 10 ms 粒度的标志轮询；传输本身由中断完成。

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

SPI 参数：主模式、双线、8 位、`SPI_POLARITY_LOW`、
`SPI_PHASE_1EDGE`（Mode 0）、分频 16、MSB 先行、软件 NSS、
`SPI_CRCCALCULATION_DISABLED`。`HAL_NVIC_SetPriority(SPI1_IRQn, 2U, 0U)`。

### 关键参数与调优

- 模式 0（CPOL=0、CPHA=0）与分频 16：84 MHz APB2 下约 5.25 MHz，
  适合多数传感器；对时序敏感的器件（如部分 Flash）应降低分频
  或改用 Mode 3 并同步修改 `CLKPolarity` / `CLKPhase`。
- 软件 NSS：片选由 PA4 手动控制，传输前后必须成对拉低/拉高；
  若改硬件 NSS，`NSS` 要改为 `SPI_NSS_HARD_INPUT` 并把 CS 引脚
  配为 AF。
- `spi_done` 是 `volatile uint8_t`：中断与主循环共享，`volatile`
  防止编译器把等待循环优化成死循环；传输发起前必须先清零。
- 等待粒度 10 ms：演示足够；需要低延迟时改用事件标志或
  `HAL_SPI_TransmitReceive_IT` 配合回调直接处理结果。
- 本例只打印 `rx0`：验证收发路径是否打通；扩展时打印全部
  `rx[0..3]` 并对比预期响应。

### 预期输出与故障排查

预期输出：`spi-it ready`，随后 `rx0=0x..` 与 `done`。故障排查：

| 症状 | 可能原因 | 处理 |
| --- | --- | --- |
| 无 `rx0` | 中断未触发或 `spi_done` 未置位 | 检查 SPI1 IRQ 使能与回调 |
| `rx0=0x00` | 从设备无响应或 MISO 悬空 | 检查 PA6 接线与从设备上电 |
| `rx0=0xFF` | MISO 悬空被上拉 | 确认从设备 MISO 已连接 |
| 卡在等待循环 | 传输未完成 | 检查片选时序与 SPI 模式配置 |
| 数据错位 | CPOL/CPHA 与从设备不匹配 | 对照器件手册改 `CLKPolarity` / `CLKPhase` |

硬件行为 INCONCLUSIVE：未烧录、未连接真实 SPI 从设备验证。
