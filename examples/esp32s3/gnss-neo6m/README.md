# gnss-neo6m — ESP32-S3

## 目的

演示 u-blox NEO-6M GNSS 观测：UART 读取 NMEA 并审计
UBX 同步头，双核 FreeRTOS 分工。

## 原理

UART1 以 9600 baud 读取模块输出。`uart_task`（核心 0）
逐字节组装 NMEA 句子，打印 RMC/GGA/GSA；UBX 二进制
帧以同步头 `0xB5 0x62` 识别并跳过。`pps_task`（核心 1）
轮询 PPS 引脚，检测上升沿并计数。两任务用
`xTaskCreate(..., core)` 固定到双核。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| NEO-6M VCC | 3.3 V | — |
| NEO-6M GND | GND | — |
| UART TX | GPIO 4 | `CONFIG_GNSS_TX_GPIO` |
| UART RX | GPIO 5 | `CONFIG_GNSS_RX_GPIO` |
| PPS | GPIO 6 | `CONFIG_GNSS_PPS_GPIO` |

UART 端口默认 1，波特率默认 9600。

## 预期行为

烧录后串口打印 NMEA 句子（如 `NMEA RMC: $GPRMC,...`）
和每秒一次的 `PPS #N`。

## 构建

```bash
cd examples/esp32s3/gnss-neo6m
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认 NMEA 句子与 PPS 计数周期为 1 秒。

## 状态

构建 VERIFIED（Round 10）。硬件定位未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
