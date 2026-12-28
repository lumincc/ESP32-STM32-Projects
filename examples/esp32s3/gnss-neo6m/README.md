# gnss-neo6m — ESP32-S3

## 目的

演示 u-blox NEO-6M GNSS 观测：UART 读取 NMEA 并审计
UBX 同步头，双核 FreeRTOS 分工。

## 原理

UART1 以 9600 baud 读取模块输出。`uart_task`（核心 0）
逐字节组装 NMEA 句子，打印 RMC/GGA/GSA；UBX 二进制
帧以同步头 `0xB5 0x62` 识别并跳过。`pps_task`（核心 1）
轮询 PPS 引脚，检测上升沿并计数。两任务用
`xTaskCreatePinnedToCore` 固定到双核。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_GNSS_BAUD_RATE` | 9600 | 范围 4800–115200 |
| `CONFIG_GNSS_UART_PORT` | 1 | 范围 0–3 |
| 缓冲 | 256 字节 | `BUF_SIZE`，UART 驱动缓冲为 `BUF_SIZE * 2` |
| PPS 轮询 | 10 ms | 上升沿计数 |
| UBX 同步头 | `0xB5 0x62` | 识别后跳过（不解析） |

### 句子解析

- 以 `$` 起句，`\r`/`\n` 结束；`idx > 1` 才
  调用 `parse_nmea`。
- 只有 `$GP` / `$G` 开头才打印；`RMC`、
  `GGA`、`GSA` 三类分别打印，其余跳过。
- UBX 二进制帧不解析；同步头只用于
  识别与跳过。

### 故障排查

- 无 NMEA：查 TX/RX 引脚与波特率
  （默认 9600）；确认模块供电。
- 无 PPS：PPS 只轮询电平；10 ms 轮询
  间隔下上升沿计数；查 PPS 接线。
- 无定位数据：本实例只打印原始 NMEA
  句子，不解析坐标；定位结果需另行
  解码。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| NEO-6M VCC | 3.3 V | — |
| NEO-6M GND | GND | — |
| UART TX | GPIO 4 | `CONFIG_GNSS_TX_GPIO` |
| UART RX | GPIO 5 | `CONFIG_GNSS_RX_GPIO` |
| PPS | GPIO 6 | `CONFIG_GNSS_PPS_GPIO` |

UART 端口默认 1，波特率默认 9600。

### 接线要点

- TX/RX 与 PPS 分别配置；UART 驱动
  缓冲为 `BUF_SIZE * 2`。
- 两任务固定到双核：uart_task 核心 0，
  pps_task 核心 1。

## 预期行为

烧录后串口打印 NMEA 句子（如 `NMEA RMC: $GPRMC,...`）
和每秒一次的 `PPS #N`。

### 预期输出示例

```text
GNSS UART 1: TX GPIO 4, RX GPIO 5, PPS GPIO 6, 9600 baud; UBX sync B5 62
NMEA RMC: $GPRMC,123456.00,A,0000.0000,N,00000.0000,E,0.0,0.0,010126,,A*...
PPS #1
PPS #2
```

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

### 验证要点

- NMEA 句子逐行打印；PPS 每秒一次
  计数。
- UBX 帧不打印；坐标不解析，属预期。

## 状态

构建 VERIFIED（Round 10）。硬件定位未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
