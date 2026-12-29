# iperf3-client

## 目的

在 ESP32-S3 上运行一个 iperf3 客户端，对标准 `iperf3 -s`
服务器做 TCP 吞吐测试：正向（设备发送）与反向（`-R`，设备
接收），并行流至多 8 路。控制台经 USB-Serial-JTAG，纯软件
无外设。

## 原理

- 启动时以 Kconfig 的 SSID/密码加入 Wi-Fi（最多重试 5 次），
  然后以 USB-Serial-JTAG 为 REPL 设备启动 `esp_console`，
  提供 `iperf3` 命令与内置 `help`。
- 控制连接按 iperf3 线协议走：先发 cookie（32 位十六进制
  字符串，NUL 结尾），读回 4 字节小端协议版本号；再发 JSON
  参数（`tcp`、`time`、`reverse`、`parallel`、`len`、
  `interval`、`nodelay` 等）；等待服务器状态 JSON
  `{"state":4}`（TEST_STARTED）。
- 随后为每路并行流打开一条数据连接并发送同一 cookie 以
  建立关联；等待 `{"state":3}`（EXCHANGE_TEST_RESULTS）后
  以 `esp_timer` 截止时间启动流任务。
- 正向：各流任务从同一共享块缓冲发送（块大小 `-l`，默认
  128 KiB，8 路共用一份，避免多路大缓冲耗尽内部堆）；
  反向：各流任务接收并丢弃，服务器按时长关闭连接。
  主循环按 `-i` 打印区间字节数与速率，结束后打印 `[SUM]`
  汇总，再发 `{"state":5}` 取回服务器结果 JSON 并原样
  打印，最后发 `{"state":8}` 与 `IPERF_DONE` 干净结束。
- 任何一步失败都会尝试发 `{"state":7}`（ERROR）并关闭
  控制连接；控制连接收发超时 15 秒。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| USB-Serial-JTAG | GPIO 19 / GPIO 20 | ESP32-S3 原生 USB 口，控制台与日志共用 |
| Wi-Fi 天线 | 板载 | `IPERF3_WIFI_SSID` / `IPERF3_WIFI_PASSWORD` |

无外设接线。服务器默认 `192.168.1.100:5201`，可用
`IPERF3_SERVER_HOST` / `IPERF3_SERVER_PORT` 或命令
`-c` / `-p` 覆盖。

## 预期行为

- 启动后打印 `Wi-Fi connected` 与
  `iperf3-client ready (console on USB-Serial-JTAG)`，
  出现 `iperf3>` 提示符。
- 输入 `iperf3 -c <服务器> -t 10 -P 4` 后打印
  `server protocol version 5`，随后按秒打印区间速率，
  测试结束打印 `[SUM]` 与服务器 `server results:` JSON。
- `iperf3 -R` 时设备接收，速率由服务器发送决定；
  Wi-Fi 未连接时命令直接拒绝并提示。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/iperf3-client
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

在另一台机器上运行 `iperf3 -s`，在控制台输入
`iperf3 -c <服务器IP> -t 10`，观察区间速率与 `[SUM]`。
硬件未在自动化会话中烧录与观察，行为状态为
`INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建
  0 个 `warning:`，`iperf3-client.bin` 0xc2d30 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 限制：仅 TCP（无 UDP）；并行流上限 8；结果 JSON 缓冲
  上限 16 KiB；只处理首个 `getaddrinfo` 结果；不保存
  配置到 NVS，Wi-Fi 与服务器均由 Kconfig/命令行给出。
