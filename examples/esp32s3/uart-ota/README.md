# uart-ota

## 目的

把 ESP32-S3 的 UART1 桥接为 TCP 服务：
串口字节持续写入一块 PSRAM 环形缓冲，
TCP 客户端连接时先回放缓冲中的 backlog，
再实时转发后续字节；客户端发往 TCP 的
数据则写回 UART。主机侧可用 `socat` +
`picocom` 把 TCP 端口变成串口终端，适合
在隔离的 bench 上远程查看/控制串口设备。

## 原理

- UART1（TX/RX 由 `UART_OTA_TX_GPIO` /
  `UART_OTA_RX_GPIO` 配置，默认 17/16，
  波特率 `UART_OTA_BAUD` 默认 115200，8N1）
  由 `uart_rx_task` 持续读取，字节推入
  环形缓冲（`UART_OTA_BUFFER_KB` KiB，
  默认 256，优先分配 PSRAM，失败时回落
  到内部 RAM 并打印警告）。缓冲满时
  覆盖最旧的字节；每个字节带单调递增的
  序号。
- TCP 服务器监听 `UART_OTA_TCP_PORT`
  （默认 23），同时只接受一个客户端，
  第二个连接在已有客户端时被拒绝并关闭。
- `sender_task` 在客户端连接时从最旧的
  序号开始发送 backlog，之后随新字节
  到达实时发送；断开后回到等待状态，
  下一个连接重新回放。`tcp_to_uart_task`
  把客户端读到的字节写回 UART，读到
  EOF/错误时清理连接并递增连接代次，
  通知发送任务停止。
- 方向：UART → 环形缓冲 → TCP 客户端；
  TCP 客户端 → UART。两方向互不阻塞，
  串口在无客户端时也持续捕获。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| UART1 TX → 目标设备 RX | GPIO 17 | `UART_OTA_TX_GPIO` |
| UART1 RX ← 目标设备 TX | GPIO 16 | `UART_OTA_RX_GPIO` |
| 地 | GND | — |

目标设备需共地，电平为 3.3 V TTL。

## 预期行为

- 启动打印 `backlog ring buffer: ...` 与
  `UART bridge listening on TCP port 23`。
- 客户端连接后串口打印
  `client connected: replaying N backlog bytes`，
  随后收到串口历史数据，再实时收到新字节；
  断开后打印 `client disconnected`。
- 主机侧示例（把 TCP 变为伪串口再用
  picocom 打开）：

  ```sh
  socat PTY,link=/tmp/uart-ota,rawer TCP:<设备 IP>:23 &
  picocom -b 115200 /tmp/uart-ota
  ```

  或直接用 `nc <设备 IP> 23` 查看回放与
  实时输出。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/uart-ota
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

接好目标设备后用 `nc` 或 `socat` + `picocom`
连接，发送字节并观察回显/回放。硬件未在
自动化会话中烧录与观察，行为状态为
`INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建
  0 个 `warning:`，`uart-ota.bin` 0xbeb10 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 安全说明：**无任何认证与加密**，任何能
  连上 TCP 端口的主机都可以读写串口。
  仅限隔离的 bench/局域网使用，切勿暴露
  到不可信网络。实现为独立重写，未复制
  参考仓库代码。
