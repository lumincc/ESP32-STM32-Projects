# usb-bms-can

## 目的

把通用 USB-serial BMS 的 CSV 行读入 ESP32-S3，
解析为 pack 电压/电流/单体极值，经 MCP2515 转发
为 CAN 帧 `0x300`（每 250 ms）。不绑定具体 BMS
品牌；CSV 字段顺序固定为
`pack_voltage,current,min_cell,max_cell`。

## 原理

- USB Host 只安装在根端口（`peripheral_map = BIT(0)`），
  不支持 Hub；遍历配置描述符找 CDC 数据接口
  （类 0x02 或 0x10）的 bulk IN 端点，认领后以
  64 字节传输持续接收，回调内按换行组装行并解析。
- MCP2515 驱动为纯 SPI：复位后确认配置模式，
  按 `USB_BMS_OSC_HZ`（8 或 16 MHz）写 CNF1–3
  （500 kbit/s 时 CNF2 `0x91`、CNF3 `0x01`），
  进入正常模式；发送用 LOAD_TX0 + RTS_TX0，
  标准帧 ID `0x300`、DLC 8。
- CAN 任务每 250 ms 发一帧 `0x300`，仅在最近
  3 秒内收到有效 CSV 时发送。帧布局（小端）：
  字节 0–1 `BMS_uPack`（0.01 V），字节 2–3
  `BMS_iPack`（0.1 A，int16），字节 4–5
  `BMS_uCellDelta`（mV，max−min），字节 6
  bit0 `BMS_stAlert`（pack 低于
  `USB_BMS_LOW_VOLTAGE_V` 或 delta 达到
  `USB_BMS_DELTA_ALERT_MV` 时置 1），字节 7
  保留为 0。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| USB Host D+/D- | GPIO 19 / GPIO 20 | ESP32-S3 原生 USB 口，接 BMS USB-serial 口 |
| MCP2515 SCK / MOSI / MISO | GPIO 12 / 11 / 13 | `USB_BMS_SPI_*_GPIO` |
| MCP2515 CS | GPIO 10 | `USB_BMS_SPI_CS_GPIO` |

MCP2515 经 CAN 收发器接 CAN_H/CAN_L 总线，两端
各 120 Ω 终端；5 V 逻辑模块需电平转换。

## 预期行为

- 启动打印 `MCP2515 online: 500 kbit/s, crystal
  16000000 Hz` 与 `usb-bms-can ready`；插入 BMS
  后打印 `BMS converter attached: iface ...`。
- 有 CSV 数据时 CAN 总线每 250 ms 出现一帧
  `0x300`；无数据超过 3 秒后停止发送。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/usb-bms-can
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

接 BMS 与 CAN 分析仪，观察 `0x300` 帧的电压、
电流与 delta。硬件未在自动化会话中烧录与观察，
行为状态为 `INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建
  0 个 `warning:`，`usb-bms-can.bin` 0x3f520 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 限制：仅 500 kbit/s、8/16 MHz 晶振；不做 CDC
  控制行（波特率协商）、不读 CAN 接收、不做
  帧过滤；CSV 格式固定四字段。
