# uart-echo — ESP32-S3

## 目的

演示在 UART1 上接收字节并回显到发送方。

## 原理

使用 `driver/uart.h` 的 UART 驱动。`echo_task` 用
`uart_driver_install` 安装驱动、`uart_param_config` 配置 115200
波特率、8 数据位、无校验、1 停止位、无硬件流控,然后
`uart_set_pin` 指定 TX/RX 引脚。循环里用
`uart_read_bytes` 读取最多 1023 字节,再用
`uart_write_bytes` 把收到的字节写回。关键参数:UART1、GPIO 17
TX、GPIO 16 RX、115200 波特率。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_UART_ECHO_PORT_NUM` | 1 | 范围 0–2；UART0 为 USB 串口控制台 |
| `CONFIG_UART_ECHO_BAUD_RATE` | 115200 | 范围 1200–115200 |
| `CONFIG_UART_ECHO_TXD` / `_RXD` | 17 / 16 | TX/RX 引脚 |
| `CONFIG_UART_ECHO_TASK_STACK_SIZE` | 3072 | 范围 1024–16384 |
| 读超时 | 20 ms | `uart_read_bytes` |
| 缓冲 | 1024 字节 | 驱动缓冲为 `BUF_SIZE * 2` |

`echo_task` 优先 10；`len > 0` 时打印
`Recv (N bytes): ...` 后回显；`len == 0`
时静默循环。分配失败时打印日志并删除任务。

### 故障排查

- 无回显：确认外部串口设备 TxD 接
  GPIO 16、RxD 接 GPIO 17、GND 共地；
  波特率须一致。
- 读超时：20 ms 内无字节则静默循环；
  终端发送后应立即回显。
- 栈不足：`TASK_STACK_SIZE` 默认 3072；
  增大时改 `CONFIG_UART_ECHO_TASK_STACK_SIZE`。

### 帧格式与边界

- 串口格式固定：8 数据位、无校验、1
  停止位、无硬件流控；发送端须用
  相同格式，否则回显字节错位。
- 单次读取上限 1023 字节（`BUF_SIZE - 1`）；
  超长输入按块回显；`data[len] = '\0'`
  仅用于日志打印，回显长度为 `len`。
- `uart_driver_install` 的驱动缓冲为
  `BUF_SIZE * 2`（2048）；接收缓冲
  `malloc(BUF_SIZE)` 失败时删除任务。

### 回显语义与边界

- `echo_task` 优先 10；安装顺序为先
  `uart_driver_install`、再 `uart_param_config`、
  再 `uart_set_pin`。`uart_driver_install` 的
  发送缓冲与队列均为 0；`malloc` 失败时
  `vTaskDelete(NULL)` 直接结束任务。
- `uart_read_bytes` 的超时为
  `20 / portTICK_PERIOD_MS`（2 个 tick、
  约 20 ms）；`len > 0` 时先 `data[len] =
  '\0'` 再以 `%s` 打印（二进制字节会
  影响显示），回显长度仍为 `len`。
  `len == 0` 时静默循环，无日志。
  `app_main` 只创建任务，不打印日志。

### 任务与安装语义与边界

- `app_main` 只 `xTaskCreate(echo_task,
  "uart_echo_task", TASK_STACK_SIZE, NULL,
  10, NULL)`，无其他日志；`echo_task`
  先打印 `UART%d: TX GPIO %d, RX GPIO %d,
  %d baud`，再安装驱动。
- `uart_driver_install` 的参数为
  `(UART_PORT, BUF_SIZE * 2, 0, 0, NULL, 0)`；
  `uart_param_config` 用 `UART_DATA_8_BITS`、
  `UART_PARITY_DISABLE`、`UART_STOP_BITS_1`、
  `UART_HW_FLOWCTRL_DISABLE`、
  `UART_SCLK_DEFAULT`。`malloc` 失败时
  `vTaskDelete(NULL)` 直接结束任务。
- 循环内 `uart_read_bytes` 的 `maxlen` 为
  `BUF_SIZE - 1`（1023）；`len > 0` 时
  先 `data[len] = '\0'` 再打印 `%s`，
  回显长度为 `len`；`len == 0` 时
  静默循环。

### 配置与循环语义与边界

- `uart_config` 的 `data_bits` 为
  `UART_DATA_8_BITS`、`parity` 为
  `UART_PARITY_DISABLE`、`stop_bits` 为
  `UART_STOP_BITS_1`、`flow_ctrl` 为
  `UART_HW_FLOWCTRL_DISABLE`、
  `source_clk` 为 `UART_SCLK_DEFAULT`。
  `UART_PORT`、`UART_BAUD_RATE`、
  `UART_TXD`、`UART_RXD` 与
  `TASK_STACK_SIZE` 均为宏别名。
- `echo_task` 的日志打印在
  `uart_driver_install` 之前；`data`
  以 `malloc(BUF_SIZE)` 分配，
  失败打印 `Failed to allocate receive buffer`
  并 `vTaskDelete(NULL)`。循环内
  `uart_read_bytes` 的 `maxlen` 为
  `BUF_SIZE - 1`（1023），超时为
  `20 / portTICK_PERIOD_MS`。
- `uart_write_bytes` 用 `ESP_ERROR_CHECK`；
  `app_main` 的 `xTaskCreate` 返回值
  未检查。`data[len] = '\0'` 只用于
  `%s` 打印，回显长度仍为 `len`。

## 接线

需要外部器件:一个 3.3 V 的 USB 转串口设备。

| 信号 | 默认 | 可配置项 |
| --- | --- | --- |
| UART 端口 | UART1 | `CONFIG_UART_ECHO_PORT_NUM` |
| TX (TxD) | GPIO 17 | `CONFIG_UART_ECHO_TXD` |
| RX (RxD) | GPIO 16 | `CONFIG_UART_ECHO_RXD` |
| 波特率 | 115200 | `CONFIG_UART_ECHO_BAUD_RATE` |
| 地 | GND | — |

外部串口设备的 TxD 接 GPIO 16, RxD 接 GPIO 17, GND 共地。
UART0 是 USB 串口控制台,本实例不使用。用 `idf.py menuconfig`
在 *UART Echo Configuration* 里改端口、引脚或波特率,或直接
编辑 `sdkconfig.defaults`。

### 接线要点

- 外部串口设备 TxD→GPIO 16（RX）、
  RxD→GPIO 17（TX）、GND 共地。
- UART0 不使用；UART1 为回显口。

## 预期行为

烧录后,在 UART1 串口终端输入字符,同一终端会收到回显。
串口日志记录接收到的字符串,例如:

```text
I (xxx) uart_echo: Recv (5 bytes): hello
```

### 预期输出示例

```text
UART1: TX GPIO 17, RX GPIO 16, 115200 baud
Recv (5 bytes): hello
```

## 构建

```bash
cd examples/esp32s3/uart-echo
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`,已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行:

```bash
idf.py flash monitor
```

验证:在外部串口终端发送字节,确认回显;可用
`tools/serial-echo-check.py` 检查回显:

```bash
python3 tools/serial-echo-check.py --port /dev/ttyUSB0 --baud 115200
```

### 验证要点

- 终端发送后立即回显；串口日志
  打印 `Recv (N bytes): ...`。
- 无字节时静默循环。

## 状态

构建 VERIFIED(Round 1)。硬件回显未烧录验证,记 INCONCLUSIVE,
未运行的验证明说未运行。
