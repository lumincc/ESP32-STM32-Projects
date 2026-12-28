# jk-bms-can — ESP32-S3

## 目的

演示 JK BMS 通过 CAN 总线广播帧的监听与解析，
不向总线发送帧。

## 原理

本实例用 ESP-IDF 旧 TWAI 驱动的监听模式：
`TWAI_GENERAL_CONFIG_DEFAULT` 设置 TX/RX 引脚与
`TWAI_MODE_LISTEN_ONLY`，`TWAI_TIMING_CONFIG_500KBITS`
（`CONFIG_JK_BMS_BITRATE` 默认 500，可选 250/100/125）
配置时序，`TWAI_FILTER_CONFIG_ACCEPT_ALL` 接受全部
帧。`twai_driver_install` 后 `twai_start`，主循环
以 100 ms 超时调用 `twai_receive`。`log_frame` 打印
帧 ID、DLC 与 8 字节数据；对 0x0500 解码状态、
电压（`be16` 除以 100）、电流（有符号除以 100）
与 SOC；对 0x0501–0x0509 按每帧 3 个单体、
大端毫伏（除以 1000）解码单体电压。
独立实现重写，参考 MIT 的 `sande5h/jk-bms-can-esp32`
（ESP-IDF 6.0）结构；本实例按 5.5 旧 TWAI API
实现，完整帧集与温度帧未解码。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| CAN TX | GPIO 17 | `CONFIG_JK_BMS_TX_GPIO` |
| CAN RX | GPIO 18 | `CONFIG_JK_BMS_RX_GPIO` |
| CAN_H / CAN_L | 经 CAN 收发器 | — |
| 120Ω 终止电阻 | 总线两端各一 | — |

监听模式下 TX 引脚不发帧，但仍保留接线；收发器
与 P5 扩展口按板上标注接线。JK BMS 可得性未确认。

## 预期行为

烧录后串口打印监听启动行，随后每帧打印
`CAN id 0x... dlc 8 data ...`；0x0500 帧附带
BMS 状态/电压/电流/SOC 行，0x0501–0x0509 附带
单体电压行。无 JK BMS 上线时无帧输出。

## 构建

```bash
cd examples/esp32s3/jk-bms-can
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：把 JK BMS 接入 500 kbps 总线，确认帧 ID
与单体电压随 BMS 数据变化；若 BMS 用其他波特率，
改 `CONFIG_JK_BMS_BITRATE` 再烧录。

## 状态

构建 VERIFIED（Round 13）。硬件未烧录验证，记
INCONCLUSIVE；JK BMS 可得性未确认，未运行的验证
明说未运行。
