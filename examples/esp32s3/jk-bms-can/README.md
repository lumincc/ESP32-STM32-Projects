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

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_JK_BMS_BITRATE` | 500 kbps | `timing_for` 只支持 500/250/100/125 kbps，其余值回退 125 kbps；BMS 波特率不匹配时无帧 |
| `CONFIG_JK_BMS_TX_GPIO` / `_RX_GPIO` | 17 / 18 | 监听模式下 TX 不发帧，但驱动仍占用该引脚 |
| 接收超时 | 100 ms | `twai_receive` 循环超时；无帧时静默循环 |
| 过滤器 | accept-all | 接收全部帧，含非 BMS 帧 |

### 帧解码表

| 帧 ID | 字段 | 编码 |
| --- | --- | --- |
| 0x0500 | `data[0]` 状态 | 原始字节 |
| 0x0500 | `data[1..2]` 总电压 | 大端除以 100 → V |
| 0x0500 | `data[3..4]` 电流 | 有符号大端除以 100 → A |
| 0x0500 | `data[5]` SOC | 原始字节，% |
| 0x0501–0x0509 | 每帧 3 个单体 | 大端除以 1000 → V；帧偏移 = `(id - 0x0501) * 3 + 1` |
| 其他 ID | 仅打印原始帧 | 不解码 |

解码仅在 `data_length_code >= 6` 时进行；短帧只
打印原始数据。完整帧集与温度帧未解码。

### 故障排查

- 无任何帧：核对波特率、CAN_H/CAN_L 极性与
  120Ω 终止电阻；监听模式下 TX 引脚不发帧，
  但仍需正确接线。
- 帧 ID 出现但单体电压异常：确认帧为 0x0501–
  0x0509 且 DLC ≥ 6；短帧只打印原始数据。
- 驱动安装失败：ESP-IDF 5.5 旧 TWAI API 与
  6.0 API 不同；本实例按 5.5 实现，不可照搬
  上游 6.0 代码。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| CAN TX | GPIO 17 | `CONFIG_JK_BMS_TX_GPIO` |
| CAN RX | GPIO 18 | `CONFIG_JK_BMS_RX_GPIO` |
| CAN_H / CAN_L | 经 CAN 收发器 | — |
| 120Ω 终止电阻 | 总线两端各一 | — |

监听模式下 TX 引脚不发帧，但仍保留接线；收发器
与 P5 扩展口按板上标注接线。JK BMS 可得性未确认。

### 接线要点

- 收发器供电与 ESP32-S3 共地；CAN_H/CAN_L
  互换会使总线无帧或错误帧。
- 总线两端各需 120Ω 终止电阻，中间节点
  不加；缺失终止电阻时帧可能间歇丢失。

## 预期行为

烧录后串口打印监听启动行，随后每帧打印
`CAN id 0x... dlc 8 data ...`；0x0500 帧附带
BMS 状态/电压/电流/SOC 行，0x0501–0x0509 附带
单体电压行。无 JK BMS 上线时无帧输出。

### 预期输出示例

```text
JK BMS CAN listen-only: TX GPIO 17, RX GPIO 18, 500 kbps, accept-all filter
CAN id 0x500 dlc 8 flags 0x0 data 01 3A 8C 00 12 58 ...
  BMS: state 1, voltage 48.20 V, current 0.18 A, SOC 88%
```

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

### 验证要点

- 先看启动行确认波特率与引脚，再看帧 ID 是否
  出现；无帧先查波特率与极性。
- 0x0500 的电压/电流/SOC 与 0x0501–0x0509
  的单体电压应随 BMS 状态变化；静止时数值
  基本恒定属正常。
- 本实例只监听，不发送帧；不要期待总线回
  显或应答。

## 状态

构建 VERIFIED（Round 13）。硬件未烧录验证，记
INCONCLUSIVE；JK BMS 可得性未确认，未运行的验证
明说未运行。
