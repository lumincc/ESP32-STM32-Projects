# ld2410c — ESP32-S3

## 目的

演示 LD2410C 24 GHz mmWave 存在传感器经 UART 输出
moving/still 目标距离与能量，并以状态变化日志与
5 秒心跳报告状态。

## 原理

LD2410C 以 UART（默认 115200、8 位、无校验、1 停止位）
输出帧：`AA FF 04` 头、帧类型字节、数据、尾 `55 FE`。
类型 `0x00` 为 moving/still 检测帧（12 字节）：字节
4–5 为 moving 距离（小端，cm）、字节 6 为 moving
能量（0–255）、字节 7–8 为 still 距离（小端，cm）、
字节 9 为 still 能量。`handle_frame` 以尾 `55 FE` 判
帧结束，类型 `0x01`（门能量帧）只计数不解码；状态
由能量是否大于 0 决定（none / moving / still /
moving+still），只在状态变化时打印 `State change`，
并每 `CONFIG_LD2410C_HEARTBEAT_MS`（默认 5000 ms）
打印心跳（含帧数与坏帧数）。可选 SSD1306 显示
（`CONFIG_LD2410C_OLED_ENABLED`，默认关闭）以两行
能量条在状态变化时刷新。独立实现重写，参考 MIT 的
`8enSmith/presence-sensor`（PlatformIO + Wokwi 模拟器）
结构；雷达协议与引脚已按 Hi-Link 资料复核，
模组可用性未确认。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| LD2410C VCC | 5 V | — |
| LD2410C GND | GND | — |
| UART TX | GPIO 6 | `CONFIG_LD2410C_TX_GPIO` |
| UART RX | GPIO 5 | `CONFIG_LD2410C_RX_GPIO` |
| UART 端口 | UART1 | `CONFIG_LD2410C_UART_PORT` |
| UART 波特率 | 115200 | `CONFIG_LD2410C_BAUD` |
| OLED SDA（可选） | GPIO 8 | `CONFIG_LD2410C_OLED_SDA_GPIO` |
| OLED SCL（可选） | GPIO 9 | `CONFIG_LD2410C_OLED_SCL_GPIO` |

模块需 5 V 供电（ESP32-S3 的 3.3 V 不够）；UART
TX/RX 按上表接线。OLED 可选，默认关闭；启用时
地址 0x3C、400 kHz。

## 预期行为

烧录后串口打印启动行，随后只在状态变化时打印
`State change: ...`，每 5 秒打印 `Heartbeat: ...`。
有人移动时 moving 能量大于 0；静止目标时 still
能量大于 0；无人时状态为 none。OLED 启用时
状态变化刷新能量条。

## 构建

```bash
cd examples/esp32s3/ld2410c
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认状态变化与心跳日志随有人/无人变化；
门能量帧（类型 0x01）不解码。模组可用性未确认，
硬件状态记 INCONCLUSIVE。

## 状态

构建 VERIFIED（Round 21）。硬件未烧录验证，记
INCONCLUSIVE；LD2410C 模组可用性未确认，
未运行的验证明说未运行。
