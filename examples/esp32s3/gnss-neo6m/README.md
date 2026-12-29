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

### 句子语义与边界

- `uart_task` 每轮读 1 字节（超时 100 ms）；`$`
  重置 `idx` 并置 `line[0]`，`\r` 或 `\n` 在
  `idx > 1` 时才调用 `parse_nmea`，其余字节在
  `idx < BUF_SIZE - 1` 时追加，超出部分静默丢弃，
  无溢出标记。`parse_nmea` 只接受 `$GP` 或 `$G`
  开头，再以 `strstr` 匹配 `RMC`/`GGA`/`GSA`
  子串；其余句子跳过，不解析坐标或校验和。
- `UBX_SYNC_1`/`UBX_SYNC_2` 只在启动日志中
  打印，解析路径未使用：UBX 二进制字节按普通
  字节处理，靠 `$` 重同步；二进制内容不会触发
  打印。
- `pps_task` 以 10 ms 轮询 PPS 电平，只在
  上升沿计数（`last` 初值 `false`）；`uart_driver_install`
  用 `BUF_SIZE * 2` 接收缓冲、发送缓冲与队列为 0。
  两任务分别固定到核心 0 与 1，栈为 4096 与 2048。

### 安装与任务语义与边界

- `app_main` 先 `uart_driver_install`（接收缓冲
  `BUF_SIZE * 2`、发送缓冲与队列为 0），
  再 `uart_param_config` 与 `uart_set_pin`；
  `uart_task` 用 `xTaskCreatePinnedToCore`
  栈 4096、核心 0，`pps_task` 栈 2048、
  核心 1。
- `uart_task` 每轮 `uart_read_bytes` 读 1
  字节（超时 100 ms）；`n <= 0` 时
  `continue`。`pps_task` 先设 PPS 为输入，
  以 `last` 初值 `false` 检测上升沿，
  每 10 ms 轮询一次。
- 启动日志打印 `UBX sync %02X %02X`，但
  `UBX_SYNC_1`/`UBX_SYNC_2` 常量只用于
  日志；`parse_nmea` 只用 `strncmp` 与
  `strstr`，不校验校验和、不解析坐标。

### 配置与边界语义

- `uart_config` 的 `data_bits` 为
  `UART_DATA_8_BITS`、`parity` 为
  `UART_PARITY_DISABLE`、`stop_bits` 为
  `UART_STOP_BITS_1`、`flow_ctrl` 为
  `UART_HW_FLOWCTRL_DISABLE`、
  `source_clk` 为 `UART_SCLK_DEFAULT`；
  `uart_set_pin` 的发送与接收引脚
  分别取 `CONFIG_GNSS_TX_GPIO` 与
  `CONFIG_GNSS_RX_GPIO`，其余两个
  引脚为 `UART_PIN_NO_CHANGE`。
- `uart_task` 的 `line[BUF_SIZE]`
  预置零值；`$` 时 `line[0] = '$'`、
  `idx = 1`；`\\r` 或 `\\n` 在
  `idx > 1` 时补 `\\0` 后调用
  `parse_nmea`。`pps_task` 的
  `pps_count` 为静态全局变量，
  `last` 初值 `false`，`vTaskDelay`
  10 ms；`pps_count` 在上升沿递增
  并打印 `PPS #`。
- `parse_nmea` 的 `strncmp(line, "$GP", 3)`
  与 `strncmp(line, "$G", 2)` 双重
  前缀检查；`strstr` 匹配 `RMC`、
  `GGA`、`GSA` 后直接打印整行，
  其余句子不打印。`UBX_SYNC_1` 与
  `UBX_SYNC_2` 仅出现在启动日志。

### 配置与任务语义与边界

- `uart_config` 的 `baud_rate` 取
  `CONFIG_GNSS_BAUD_RATE`；`uart_driver_install`
  的接收缓冲为 `BUF_SIZE * 2`，
  发送缓冲与队列为 0。`uart_set_pin`
  的其余两个引脚为
  `UART_PIN_NO_CHANGE`。
- `uart_task` 的 `line[BUF_SIZE]`
  预置零值，`idx` 初值 0；
  `uart_read_bytes` 取 1 字节，
  超时 100。`n <= 0` 时 `continue`；
  `$` 时 `line[0] = '$'`、`idx = 1`。
- `pps_task` 的 `last` 初值
  `false`；`level` 以
  `gpio_get_level(...) == 1` 取值，
  上升沿时 `pps_count++` 并打印。
  `pps_count` 为静态全局变量，
  `vTaskDelay` 固定 10 ms。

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
