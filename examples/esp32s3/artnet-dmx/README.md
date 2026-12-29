# artnet-dmx

## 目的

把 Wi-Fi 上的 Art-Net / sACN（E1.31）单宇宙数据转成
单口 DMX512 输出：监听 UDP 6454（Art-Net）与 5568
（sACN），把匹配宇宙的 512 通道写入 UART1 的
250 kbaud 8N2 串口，经 RS-485 收发器驱动 DMX 线。

## 原理

- Art-Net 包以 `Art-Net\0` 开头、OpCode `0x5000`
  （OpDmx）；取字节 14–15 的 Universe（Net/SubNet/
  Universe 合成）与字节 16–17 的 Length，截断到
  512 通道后写入 DMX 缓冲。
- sACN 包以 `0x00 0x10 0x00 0x10 0x00 0x40` 开头；
  宇宙在字节 106–107，长度在字节 123–124，数据
  从字节 138 起。两个协议共享同一个 512 通道缓冲。
- DMX 帧：先用 `uart_set_line_inverse` 反相 TXD
  产生 BREAK（默认 180 µs，线低），恢复极性后
  等 MAB（默认 40 µs，线高），再发起始码 `0x00`
  与 512 个通道字节；`uart_wait_tx_done` 等待发送
  完成。驱动无 BREAK 专用 API，故以极性反相实现。
- DMX 任务以 `ARTNET_DMX_REFRESH_MS`（默认 20 ms）
  最小间隔重发最新缓冲；收到新包只置脏标志，
  保证帧率上限 50 Hz。UDP 任务用 `select` 同时
  监听两个端口。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| DMX TX | GPIO 17 | `ARTNET_DMX_TX_GPIO` |
| Wi-Fi 天线 | 板载 | `ARTNET_WIFI_SSID` / `ARTNET_WIFI_PASSWORD` |

TX 经 MAX485/RS-485 收发器接 DMX512 线（DI、GND、
A/B 差分线），收发器 DE/RE 由外部或常开逻辑拉高；
DMX 终端电阻按线缆需要配置。

## 预期行为

- 启动后打印 `listening Art-Net 6454, sACN 5568` 与
  `artnet-dmx ready: Art-Net universe 0, sACN universe 1`。
- 收到匹配宇宙的包后，DMX 线以约 20 ms 间隔输出
  完整帧；控制台/调光器侧改动通道值后 DMX 灯具
  跟随变化。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/artnet-dmx
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

用 Art-Net/sACN 发送软件向该宇宙发包，观察 DMX
灯具响应。硬件未在自动化会话中烧录与观察，行为
状态为 `INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建
  0 个 `warning:`，`artnet-dmx.bin` 0xbcbc0 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 限制：单宇宙、单 DMX 口；不处理 Art-Net 地址
  发现/ArtPoll；sACN 不校验流优先权（stream
  priority）与同步字段；BREAK/MAB 时序未经硬件
  示波器验证。
