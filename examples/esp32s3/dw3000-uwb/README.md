# dw3000-uwb — ESP32-S3

## 目的

演示 DecaWave DW3000 UWB 模组通过 SPI 复位与寄存器
读写，并确认芯片 ID；测距协议未实现。

## 原理

本实例用 SPI2（模式 0，`CONFIG_DW3000_SPI_CLOCK_HZ`
默认 1000000 Hz）访问 DW3000：`dw3000_reset` 拉低 RST
10 ms 后抬高并等待 100 ms。DW3000 SPI 命令字节为
2 位 opcode 加 6 位寄存器地址：写为 `0x00 | reg`，
读为 `0xC0 | reg`，随后以 MSB 优先发送/接收数据字节。
`dw3000_read_reg` 先发命令字节，再用 dummy 字节时钟
读出数据；写命令格式（`0x00 | reg`）已在代码注释中
说明，但本实例只做读验证。
启动时读寄存器 0x00（2 字节，期望 0x3000）验证芯片
ID，之后每 `CONFIG_DW3000_POLL_INTERVAL_MS`
（默认 1000 ms）读寄存器 0x01 系统时间（5 字节）
并打印 IRQ 引脚电平。专用 DevKit 板接线可通过
`CONFIG_DW3000_*_GPIO` 调整。独立实现重写，
参考 MIT 的 `BD8NCF/Skytrack-ESP32S3-UWB-DW3000-DevKit`
结构；双向测距（TWR）消息、脉冲配置与
距离计算未实现。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| SCK | GPIO 12 | `CONFIG_DW3000_SCK_GPIO` |
| MOSI | GPIO 11 | `CONFIG_DW3000_MOSI_GPIO` |
| MISO | GPIO 13 | `CONFIG_DW3000_MISO_GPIO` |
| CS | GPIO 10 | `CONFIG_DW3000_CS_GPIO` |
| IRQ | GPIO 14 | `CONFIG_DW3000_IRQ_GPIO` |
| RST | GPIO 15 | `CONFIG_DW3000_RST_GPIO` |
| VCC | 3.3 V | — |
| GND | GND | — |

器件为专用 DevKit 板上的 DW3000 模组；模组可用性
未确认。

## 预期行为

烧录后串口打印引脚与频率，随后打印
`Chip ID 0x3000 (expect 0x3000)`（若硬件在位）；
每 1 秒打印 `System time raw: ...` 与 IRQ 电平。
无测距数据输出——TWR 未实现。

## 构建

```bash
cd examples/esp32s3/dw3000-uwb
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认芯片 ID 为 0x3000 且系统时间字节随
时间变化；距离读数未实现，不应期待测距输出。

## 状态

构建 VERIFIED（Round 13）。硬件未烧录验证，记
INCONCLUSIVE；DW3000 模组/专用板可用性未确认，
测距协议未实现，未运行的验证明说未运行。
