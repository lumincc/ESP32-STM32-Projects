# ghostlight-node

## 目的

`ghostlight-node` 是 Round 59 的 ESP32-S3 节点核心示例。它把 W5500 以太网与双路 RS485 半双工收发和串口心跳报告组合在一个固件里，为后续的灯光协议应用层预留统一的状态入口。

本轮实现范围是可达子集：W5500 驱动核心、双 RS485 半双工收发、串口心跳。本轮不包含 Art-Net 或 sACN 应用层。

## 原理

固件在启动时初始化 NVS、网络接口和默认事件循环，然后建立 W5500 的 SPI 总线、MAC 与 PHY，安装以太网驱动并附加默认以太网 netif，最后启动驱动状态机。PHY 配置携带复位 GPIO，由 PHY 驱动完成硬件复位。

两个 RS485 端口分别使用 UART1 与 UART2，配置为 8N1、无流控的半双工 RS485 模式。每个端口各有一个任务，以 100 ms 超时轮询接收；收到字节后先累计接收计数，再把相同字节原样回发到同一端口并累计发送计数，同时打印一行十六进制摘要（最多 16 字节）。

以太网事件处理函数和两个 RS485 任务共同维护一个受互斥锁保护的 `node_state_t`：链接状态、IP 地址、每端口的收发字节计数与启动时间基。心跳任务按配置间隔读取该状态快照并打印一行心跳日志。

## 接线

默认引脚见 `main/Kconfig.projbuild`，均可通过 `menuconfig` 修改。

W5500（SPI2_HOST）：SCK GPIO 12，MOSI GPIO 11，MISO GPIO 13，CS GPIO 10，INT GPIO 9，RST GPIO 8，时钟 20000000 Hz。

RS485 端口 1（UART1）：TX GPIO 17，RX GPIO 16。

RS485 端口 2（UART2）：TX GPIO 21，RX GPIO 20。

两路 RS485 均使用 115200 波特率，半双工模式下由 UART 驱动自动管理发送使能方向，外部收发器只需将方向引脚接至对应 TX 引脚或使用自带自动方向控制的模块。

## 预期行为

启动后串口打印 `Ghostlight node ready` 行，列出 CS、两路 RS485 的 TX/RX、波特率与心跳间隔。以太网驱动启动后打印 `Ethernet started`；链路建立后打印 `Ethernet link up`，DHCP 取得地址后打印 `Ethernet got IP`。链路中断时打印 `Ethernet link down`。

每路 RS485 收到数据时打印一行十六进制摘要，并把字节原样回发到同一端口。心跳任务按间隔打印：

`heartbeat: eth_link=up eth_ip=192.168.1.10 rs485_1 rx=12 tx=12 rs485_2 rx=0 tx=0 uptime=20s`

未取得 IP 时 `eth_ip` 显示为 `0.0.0.0`，`eth_link` 显示为 `down`。

## 构建

在 `examples/esp32s3/ghostlight-node` 目录下执行：

```sh
source ~/esp/esp-idf/export.sh
idf.py fullclean
idf.py build
```

构建目标为 ESP-IDF v5.5.6 的 `esp32s3`，`sdkconfig.defaults` 已启用 `CONFIG_ETH_SPI_ETHERNET_W5500` 并写入全部 Kconfig 默认值。

## 烧录与验证

接好 W5500 与 RS485 线路后烧录并监视串口：

```sh
idf.py -p <PORT> flash monitor
```

验证点：启动日志出现 `Ghostlight node ready`；连接网线后出现 `Ethernet link up` 与 `Ethernet got IP`；向任一 RS485 端口发送字节后，串口打印十六进制摘要且对端收到原样回发；心跳行按间隔刷新计数与 uptime。未接硬件时只能确认固件构建成功，硬件行为需要实物验证。

## 状态

构建状态：VERIFIED。`idf.py fullclean && idf.py build` 退出码 0，`warning:` 计数 0，`ghostlight-node.bin` 大小为 `0x65dc0`（417216 字节），应用分区剩余 60%。

硬件状态：INCONCLUSIVE。本轮未连接 W5500 或 RS485 硬件，未烧录、未监视、未复位任何设备，链路、IP 与回发行为均未实测。

范围：仅 W5500 驱动核心加双 RS485 半双工加串口心跳；Art-Net/sACN 应用层不在本轮范围内。
