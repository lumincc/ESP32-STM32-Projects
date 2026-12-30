# NetLink 协议核心

## 目的

本实例在 ESP32-S3 上实现 Sega Saturn NetLink 的纯协议核心。固件从 UART 读取字节，解析拨号字符串、维护呼叫状态机、处理分片数据包，并对 HDLC/PPP 协商帧给出骨架响应。它只处理协议字节，不包含任何电话线硬件逻辑。

## 原理

拨号解析把输入分为 `PPP`（全数字）、`WAIT`（`#0XX#` 形式，游戏编号为 `0` 与 `#` 之间的两位数字）、`MATCH`（`#NXX#` 形式，游戏编号为 `N` 之后的二位数字）、`IGNORE`（空字符串、`0` 或以 `00` 开头）和 `UNSUPPORTED`（其余形式），并记录解析结果。呼叫状态机按 `IDLE`、`DIALING`、`WAITING_ANSWER`、`CONNECTED`、`HANGUP` 转换：命令流中的拨号字符串进入 `DIALING`，`RING` 行进入 `WAITING_ANSWER`，`ata` 应答序列进入 `CONNECTED`，跨读取块保留前缀计数的 `NO CARRIER` 匹配进入 `HANGUP` 后回到 `IDLE`。

NL 分片格式每包负载上限为 128 字节，最多 5 个分片。包头 4 字节依次为序列号、分片序号、分片总数和负载长度。解包按分片序号缓冲乱序分片，去重后按序输出，并只在期望序号到达时推进。

PPP 协商按 HDLC 解析：`0x7E` 作帧界，`0x7D 0x20` 与 `0x7D 0x60` 分别表示字面 `0x7E` 与 `0x7D`，FCS-16 使用 X.25 多项式 `0x8408` 反射、初值 `0xFFFF`、最终异或 `0xFFFF` 并小端附加。协议字段 `0x0021` 按 LCP 处理（`0xC021` 亦作 LCP 接受），`0x8021` 按 IPCP 处理。LCP Configure-Request 回以同标识符、回显选项的 Configure-Ack 骨架帧，Terminate-Request 回以 Terminate-Ack，Configure-Nak 与 Code-Reject 仅记录。IPCP Configure-Request 记录 IP 相关选项。外发帧经同一 UART 回写并计数。本实例为骨架：不建立真实链路，不转发 IP 流量。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 串行输入源 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、最大帧长与心跳周期可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。本实例为协议专用子集：无 USB 调制解调器、无线电压电路、无电话线模拟。

## 预期行为

启动日志应包含 `NetLink core ready: TX GPIO 17, RX GPIO 16, 9600 baud, max frame 1024 bytes` 和自检结果 `self-test PASS`。自检覆盖 NL 分片打包与乱序解包、拨号解析以及 LCP Configure-Request 的应答骨架，失败时打印 `self-test FAIL` 并注明失败用例。随后每 10 秒打印一次心跳，包含呼叫状态、`frames_ok`、`frames_bad`、`ppp_packets`、外发帧计数与运行时间。收到拨号字符串、`RING`、`ata` 或 `NO CARRIER` 后，呼叫状态按上述规则转换并打印。收到有效 LCP Configure-Request 后，同一 UART 回写 Configure-Ack 骨架帧。

## 构建

```sh
idf.py fullclean && idf.py build
```

在实例目录 `examples/esp32s3/netlink-core` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `NetLink core ready` 与 `self-test PASS`，并确认周期性心跳中的计数与状态。向 UART1 RX 注入 `ATD123456`、`RING`、`ata` 与 `NO CARRIER` 行，确认呼叫状态按预期转换；注入 HDLC 封装的 LCP Configure-Request，确认 UART1 TX 回写 Configure-Ack 骨架帧。

## 状态

硬件状态：INCONCLUSIVE。调制解调器与电话线硬件未核实，本实例未在真实硬件上验证。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 退出码为 0，`warning:` 出现 0 次，`netlink-core.bin` 大小为 0x2f9b0 字节（194992 字节）。协议专用范围明确：无 USB 调制解调器、无线电压电路、无电话线模拟。
