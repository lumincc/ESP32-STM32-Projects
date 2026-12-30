# Saturn NetLink 服务器

## 目的

本实例在 ESP32-S3 上实现 Saturn NetLink 的拨号、应答与 PPP 服务器协议子集。固件从 UART1 读取字节，解析拨号字符串，维护应答状态机，并作为 PPP 服务器对 LCP 与 IPCP 协商帧应答。它只处理协议字节，不包含 USB 调制解调器、无线电压电路或电话线模拟。

上游候选为 willll/ESP-SaturnModem-bridge（MIT 许可证）。本实例为独立重写，只覆盖协议专用子集：串行输入走 UART1，不使用 USB 调制解调器，不含无线电压电路，不模拟电话线。

## 原理

拨号解析把输入分为 `PPP`（全数字）、`WAIT`（`#0XX#` 形式，游戏编号为 `0` 与 `#` 之间的两位数字，`ring` 标记为真）、`MATCH`（`#NXX#` 形式，游戏编号为 `N` 之后的二位数字）、`IGNORE`（空字符串、`0` 或以 `00` 开头）和 `UNSUPPORTED`（其余形式），并记录解析结果。`ATD` 命令剥掉尾随分号与空格，跳过前导 `T` 或 `P` 后再解析；裸拨号字符串同样解析。

应答状态机按 `IDLE`、`RINGING`、`ANSWERING`、`CONNECTED`、`HANGUP` 转换，允许的转移以静态 `(from, to)` 表编码。`RING` 行使 `IDLE` 进入 `RINGING` 并累计振铃计数，`ATA` 使 `RINGING` 进入 `ANSWERING`，`CONNECT` 使 `ANSWERING` 进入 `CONNECTED`，`ATH` 或跨读取块前缀匹配的 `NO CARRIER` 使 `RINGING`、`ANSWERING`、`CONNECTED` 进入 `HANGUP` 后回到 `IDLE`。表外的转移只记录日志并忽略。

PPP 协商按 HDLC 解析：`0x7E` 作帧界，`0x7D 0x20` 与 `0x7D 0x60` 分别表示字面 `0x7E` 与 `0x7D`，FCS-16 使用 X.25 多项式 `0x8408` 反射、初值 `0xFFFF`、最终异或 `0xFFFF` 并小端附加。协议字段 `0x0021` 按 LCP 处理（`0xC021` 亦作 LCP 接受），`0x8021` 按 IPCP 处理。服务器行为：LCP Configure-Request 回以同标识符、回显选项的 Configure-Ack 并推进 LCP 阶段，Terminate-Request 回以 Terminate-Ack 并复位两个阶段，Configure-Nak、Reject 与 Echo 等仅记录。IPCP Configure-Request 在 IP 选项为 `0.0.0.0` 时以服务器 IP `192.168.0.1` 应答并记录对端 IP，否则回显请求的 IP；Terminate-Request 回以 Terminate-Ack。进入 `CONNECTED` 时本端发出 LCP Configure-Request（标识符递增，MRU 选项 `0x01` 长度 4 取值 1500，异步控制字符映射选项 `0x02` 长度 6 全零）与 IPCP Configure-Request（IP 选项 `0x03` 取 `192.168.0.1`）。外发帧经同一 UART 回写并计数。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 串行输入源 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、最大帧长、心跳周期与服务器 IP 可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。本实例为协议专用子集：无 USB 调制解调器、无线电压电路、无电话线模拟。

## 预期行为

启动日志应包含 `Saturn NetLink server ready: TX GPIO 17, RX GPIO 16, 9600 baud, max frame 1024 bytes` 和自检结果 `self-test PASS`。自检覆盖拨号解析用例、应答转移表、HDLC 封装的 LCP Configure-Request 应答骨架以及 IPCP 零地址应答，失败时打印 `self-test FAIL: <name>`。随后每 10 秒打印一次心跳，包含应答状态、LCP 与 IPCP 阶段、`frames_ok`、`frames_bad`、`ppp_packets`、外发帧计数、振铃计数与运行时间。收到 `RING`、`ATA`、`CONNECT`、`ATH` 或 `NO CARRIER` 后，应答状态按上述规则转换并打印。收到有效 LCP Configure-Request 后，同一 UART 回写 Configure-Ack；收到 IPCP Configure-Request 时，对端请求 `0.0.0.0` 的情形回写携带 `192.168.0.1` 的 Configure-Ack。

## 构建

```sh
idf.py fullclean && idf.py build
```

在实例目录 `examples/esp32s3/saturn-netlink` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `Saturn NetLink server ready` 与 `self-test PASS`，并确认周期性心跳中的计数与状态。向 UART1 RX 注入 `ATD123456`、`RING`、`ATA`、`CONNECT`、`ATH` 与 `NO CARRIER` 行，确认应答状态按预期转换；注入 HDLC 封装的 LCP Configure-Request，确认 UART1 TX 回写同标识符的 Configure-Ack；注入请求 `0.0.0.0` 的 IPCP Configure-Request，确认回写携带 `192.168.0.1` 的 Configure-Ack。

## 状态

硬件状态：INCONCLUSIVE。调制解调器与电话线硬件未核实，本实例未在真实硬件上验证。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 退出码为 0，`warning:` 出现 0 次，`saturn-netlink.bin` 大小为 0x2f800 字节（194560 字节）。协议专用范围明确：无 USB 调制解调器、无线电压电路、无电话线模拟。
