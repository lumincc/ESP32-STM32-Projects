# obd-kline

## 目的

用 UART 直接说 ISO 14230-4（KWP2000）协议读 OBD-II
K-Line：快速/慢速初始化建立会话，读取 mode 01 实时
PID 与 mode 03 存储故障码（DTC）。不依赖 ELM327、
不绑定屏幕或特定收发器。

## 原理

- K-Line 以 10400 baud、8N1 运行。帧格式为
  `68 target source (len|0xF0) data... xor-checksum`；
  收帧校验格式字节、长度与异或校验和。
- 快速初始化：反相 TXD 保持线低 25 ms，再恢复
  25 ms，随后发 StartCommunication（PID `0x81`，
  数据 `0x00`），等回显 `0x81 0x00`。
- 慢速初始化（5 baud）：TX 引脚切为 GPIO 按 200 ms
  每位发送地址 `0x33`（起始位、LSB 先行、停止位），
  再切回 UART；等同步 `0x55`（400 ms 内），读两个
  关键字（100 ms 内），回送地址补码 `0xCC`，最后
  同样发 StartCommunication。
- 会话建立后，`pid <hex>` 发 mode 01 请求并解码
  常见 PID（转速、车速、水温、MAF、节气门、负荷、
  进气压力、氧传感器），`dtc` 读 mode 03 并按
  P/C/B/U 格式打印，`live` 循环轮询一组常用 PID。
- 控制台经 USB-Serial-JTAG，命令为 `init`、`pid`、
  `dtc`、`live`。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| K-Line TX | GPIO 17 | `OBD_KLINE_TX_GPIO` |
| K-Line RX | GPIO 16 | `OBD_KLINE_RX_GPIO` |
| 控制台 | GPIO 19 / GPIO 20 | ESP32-S3 原生 USB 口 |

TX/RX 经 K-Line 收发器（L9637D 或同类）接 OBD-II
插座 7 号针（K-Line）与 4 号针（地）；收发器电源
与地与开发板共地。ECU 侧上电后 K-Line 空闲为高电平。

## 预期行为

- 启动后出现 `obd>` 提示符。
- `init fast` 打印 `init fast: OK`（或 FAILED），
  `init slow` 同理；随后 `pid 0c` 打印转速，
  `dtc` 打印故障码列表（无码时打印 `dtc: none
  stored`），`live` 轮询三轮常用数据。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/obd-kline
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

接 K-Line 后依次输入 `init fast`、`pid 0c`、`dtc`。
硬件未在自动化会话中烧录与观察，行为状态为
`INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建
  0 个 `warning:`，`obd-kline.bin` 0x3f1f0 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 限制：仅 KWP2000/ISO 9141-2 K-Line，不支持 CAN；
  慢速初始化不处理 ISO 9141-2 的 W4/W5 细节；
  DTC 写入/清除（mode 04）未实现；会话超时后需
  重新 `init`。
