# ax25-decode

## 目的

在 ESP32-S3 上通过 UART 接收 KISS 封装的 AX.25 帧，解出
APRS 数据包并经 Wi-Fi 转发到 APRS-IS 服务器。仅串行输入，
不接射频硬件，不绑定 AIOC 接口。

## 原理

- UART1 以 1200 baud、8N1 接收字节，UART 读取任务逐字节
  喂给 KISS 解析器。解析器是 `WAIT_FEND` / `IN_FRAME` /
  `ESCAPE` 三态机：`0xC0`（FEND）定界帧，帧内 `0xDB 0xDC`
  表示字面 `0xC0`，`0xDB 0xDD` 表示字面 `0xDB`；流开头
  首个 FEND 之前的部分帧丢弃，两个 FEND 之间的空帧忽略，
  缓冲上限 512 字节，溢出或非法转义时丢弃当前帧。
  帧首字节为 KISS 命令：`0x00` 为数据帧（其余为原始
  AX.25 帧），`0x01` 断开、`0x04` 设参数及其他命令忽略。
- `ax25_decode` 解析 AX.25 地址字段：目的和源地址各 7
  字节，每字节左移 1 位编码 ASCII，取右移 1 位还原字符；
  最后一字节的位 4:1 为 SSID，位 0 为地址扩展标志。源
  地址扩展标志为 0 时继续读转发站地址（各 7 字节），
  直到某地址最后一字节的扩展标志为 1。地址后是控制字节
  和协议 ID 字节，信息字段随之而来。解码失败（长度不足、
  地址字段截断、转发站超过 8 个）时记录并丢弃该帧。
- 仅当控制字节为 `0x03` 且 PID 为 `0xF0` 的 UI 帧才作
  APRS 处理：日志打印源、目的、转发站和原始信息载荷，
  并重构为 `SRC>DST,digi1,digi2:payload` 行。
- Wi-Fi 以 STA 模式加入配置网络，断开时自动重连。APRS-IS
  任务经 TCP 连接配置服务器（默认 `rotate.aprs.net:14580`），
  发送 `user <CALLSIGN> pass <PASSCODE> vers ESP32-AX25 1.0`
  登录并读取服务器 `welcome` 行；连接断开后以 5 秒间隔
  重连。`AX25_PASSCODE` 为非 0 时直接使用该值，为 0 时
  按标准哈希由大写呼号（补空格至 6 字符）计算。启用
  `AX25_FORWARD` 且 APRS-IS 已连接时，转发重构后的行
  （以 `\r\n` 结尾）。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| UART1 RX（KISS 输入） | GPIO 16 | `AX25_UART_RX_GPIO` |
| UART1 TX | GPIO 17 | `AX25_UART_TX_GPIO` |
| 控制台 | GPIO 19 / GPIO 20 | ESP32-S3 原生 USB 口 |
| Wi-Fi 天线 | 板载 | `AX25_WIFI_SSID` / `AX25_WIFI_PASSWORD` |

不需要射频硬件。KISS 数据由串行上游（如 KISS 模式的
TNC 或串口主机）送入 RX 引脚，与开发板共地；波特率由
`AX25_UART_BAUD` 配置，默认 1200。

## 预期行为

- 启动后打印 `Wi-Fi connected` 与
  `ax25-decode ready (UART1 1200 baud, RX GPIO 16)`。
- APRS-IS 连接成功后打印 `APRS-IS welcome: ...`。
- 收到 UI 帧时打印形如
  `APRS N0CALL-1>APRS via WIDE1-1,WIDE2-1:!3407.00N/11618.00W>test`
  的行，并把重构行转发到 APRS-IS。
- 解码失败的帧打印 `AX.25 decode failed` 后丢弃；非 UI
  帧仅记调试日志。APRS-IS 断开时打印连接失败信息，
  5 秒后重试。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/ax25-decode
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

烧录由操作者执行。监视串口应先看到 Wi-Fi 与 APRS-IS
连接日志，再给 UART1 RX 送入一帧 KISS 封装的 UI 帧，
观察 `APRS ...` 解码行与转发行为。硬件未在自动化
会话中烧录与观察，行为状态为 `INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建
  0 个 `warning:`，`ax25-decode.bin` 0xbf520 字节，
  即 783600 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 限制：仅处理串行 KISS 输入，无射频与 AIOC 绑定；KISS
  数据帧无校验和，解码只校验长度与地址字段结构；
  转发站上限 8 个，载荷截断至 255 字节；APRS-IS 欢迎
  行仅记录不解析。
