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

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_DW3000_SPI_CLOCK_HZ` | 1000000 | SPI2 模式 0 时钟；范围 100000–10000000。读失败时先降到 500000 再排查接线 |
| `CONFIG_DW3000_POLL_INTERVAL_MS` | 1000 | 系统时间轮询间隔；范围 100–5000 |
| 复位脉冲 | 10 ms 低 / 100 ms 等待 | `dw3000_reset` 固定时序；改动需与模组复位要求核对 |
| `max_transfer_sz` | 16 | SPI 总线最大传输字节；只够命令字节 + 5 字节系统时间 |
| 寄存器 0x00 | 期望 0x3000 | 芯片 ID，大端组装（`bytes[0] << 8 \| bytes[1]`） |
| 寄存器 0x01 | 5 字节 | 系统时间原始字节；只打印，不解码为 ns 时间戳 |

### 故障排查

- 芯片 ID 不是 0x3000 或读失败：先确认 RST 脉冲已
  执行、CS 唯一拉低、SPI 时钟降到 500000 Hz 再试。
- 系统时间字节恒定不变：模组未上电或复位等待
  不足；延长复位后的 100 ms 等待并检查 VCC/GND。
- IRQ 电平恒为 0：IRQ 引脚只作电平读数，未作
  中断；事件驱动需另加 GPIO 中断配置。
- 无距离输出：预期如此——TWR 消息、脉冲配置
  与距离计算未实现，不要误判为故障。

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

### 引脚冲突提示

默认引脚全部在 GPIO 10–15；若板上另有 I2C/SPI
占用这些引脚，需改 `CONFIG_DW3000_*_GPIO` 后
重新构建。IRQ 默认只配置为输入，不安装中断。

## 预期行为

烧录后串口打印引脚与频率，随后打印
`Chip ID 0x3000 (expect 0x3000)`（若硬件在位）；
每 1 秒打印 `System time raw: ...` 与 IRQ 电平。
无测距数据输出——TWR 未实现。

### 预期输出示例

```text
DW3000: SCK GPIO 12, MOSI GPIO 11, MISO GPIO 13, CS GPIO 10, IRQ GPIO 14, RST GPIO 15, 1000000 Hz
Chip ID 0x3000 (expect 0x3000)
System time raw: 12 34 56 78 9A, IRQ level 0
```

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

### 验证要点

- 每次上电只做一次芯片 ID 读；失败时串口打印
  `Chip ID read failed`，先查复位与时钟。
- 系统时间字节应在轮询间变化；恒定值提示
  模组未运行或复位等待不足。
- 本实例不发送写命令（`0x00 | reg` 格式仅作
  注释说明），脉冲配置与测距均未实现。

## 状态

构建 VERIFIED（Round 13）。硬件未烧录验证，记
INCONCLUSIVE；DW3000 模组/专用板可用性未确认，
测距协议未实现，未运行的验证明说未运行。
