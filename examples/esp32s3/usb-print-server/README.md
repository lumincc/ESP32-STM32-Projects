# usb-print-server

## 目的

把 USB 打印机变成网络打印机：ESP32-S3 作为 USB Host
识别 Printer class 接口并写 bulk OUT，同时在 Wi-Fi
上监听 TCP 9100（RAW / JetDirect / AppSocket），把
收到的字节原样转发给打印机。

## 原理

- USB Host 库只安装在根端口（`peripheral_map = BIT(0)`），
  不支持 Hub；一次只处理一台设备。
- 设备枚举后打开设备并取完整配置描述符，遍历
  `wTotalLength` 寻找第一个 Printer class（0x07）接口，
  记录其 bulk OUT 端点与（若存在）bulk IN 端点；
  认领接口后以 `CONFIG_PRINT_SERVER_JOB_CHUNK`
  （默认 16 KiB）分配一个 OUT 传输，状态进入 READY。
- TCP 9100 监听任务接受一个连接后，按块读入数据并
  逐块提交 bulk OUT；提交与完成由二进制信号量串行化，
  每块等待最长 5 秒；连接关闭即视为作业结束，打印
  字节总数。没有打印机时连接被关闭并丢弃作业。
- 作业结束后可选地读一次 bulk IN 状态字节
  （`PRINT_SERVER_STATUS_READ`，默认关闭）并以十六进制
  打印。
- Wi-Fi 以 Kconfig 的 SSID/密码加入，最多重试 5 次；
  未连接时仍继续启动 USB 与服务任务。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| USB Host D+/D- | GPIO 19 / GPIO 20 | ESP32-S3 原生 USB 口，焊 USB-A 母座并给打印机供电 5 V |
| Wi-Fi 天线 | 板载 | `PRINT_SERVER_WIFI_SSID` / `PRINT_SERVER_WIFI_PASSWORD` |

打印机须为标准 USB Printer class（0x07）接口。

## 预期行为

- 启动后打印 `RAW server listening on port 9100` 与
  `usb-print-server ready`；插入打印机后打印
  `printer ready: iface ... OUT ... mps ...`。
- 客户端连接后打印 `job from <IP>`，作业结束打印
  `job complete: N bytes`。拔出打印机打印
  `printer device gone`，重新插入可再次建立。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/usb-print-server
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

在主机上用 CUPS `socket://<设备IP>:9100` 或
Windows Standard TCP/IP RAW 队列打印一份文档，
观察串口 `job complete` 与打印机出纸。硬件未在
自动化会话中烧录与观察，行为状态为 `INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建
  0 个 `warning:`，`usb-print-server.bin` 0xc4be0 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 限制：仅根端口、无 Hub 支持、单设备、单作业串行；
  不做双向状态轮询（默认）、不做 mDNS/模型探测、
  不做打印驱动协商；需要打印机驱动支持 RAW 9100。
