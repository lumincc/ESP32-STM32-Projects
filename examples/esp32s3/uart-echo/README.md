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

## 预期行为

烧录后,在 UART1 串口终端输入字符,同一终端会收到回显。
串口日志记录接收到的字符串,例如:

```text
I (xxx) uart_echo: Recv (5 bytes): hello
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

## 状态

构建 VERIFIED(Round 1)。硬件回显未烧录验证,记 INCONCLUSIVE,
未运行的验证明说未运行。
