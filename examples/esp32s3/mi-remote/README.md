# mi-remote

## 目的

把 BLE 遥控器的 HID 输入采集并以文本形式打印到
串口：扫描附近广播 HID 服务（0x1812）的设备，
连接名称匹配或信号最强的一台，用 `esp_hid` 的
NimBLE HOGP 主机解码键盘式输入报告，并把按键
翻译为可读名称。没有 USB HID/UAC 设备栈时，
本实例不向主机枚举 USB 设备，只做采集与报告。

## 原理

- NimBLE 主机以 `nimble_port_freertos_init` 启动，
  `esp_hidh_init` 注册事件回调；扫描用 `ble_gap_disc`
  主动扫描，回调里解析广告数据：16 位服务 UUID
  列表含 `0x1812`（HID Service）或 Appearance
  非零时记录候选（地址、类型、RSSI、Appearance、
  名称），去重后最多保留 `MI_REMOTE_MAX_DEVICES` 个。
- 扫描超时（`BLE_GAP_EVENT_DISC_COMPLETE`）后
  优先选名称含 `MI_REMOTE_NAME_FILTER`（默认
  `MI RC`）的候选，同级时选 RSSI 最强的；
  `esp_hidh_dev_open` 交给 `esp_hid` 完成 GATT
  服务发现、报告映射解析与通知订阅。
- 输入报告经 `ESP_HIDH_INPUT_EVENT` 打印为
  `input usage=... map=... id=... len=... data=<hex>`；
  键盘式 8 字节报告（modifier + 6 键位）另解码
  为 `keys:` 行，键位变化时才打印；电池电量
  事件打印百分比；断开时 `esp_hidh_dev_free`
  释放设备并重新扫描。已连接时暂停扫描，
  断开后按 `MI_REMOTE_RESCAN_DELAY_S` 重新扫描。
- 仅 BLE（NimBLE）路径：`CONFIG_BT_BLUEDROID_ENABLED=n`、
  `CONFIG_BT_CLASSIC_ENABLED=n`，需要
  `CONFIG_BT_NIMBLE_HID_SERVICE=y` 才会编译
  `nimble_hidh.c` 的传输层。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| 串口日志 | UART0 / USB-Serial-JTAG | 默认控制台输出 |
| BLE 天线 | 板载 | 无 |

无外设接线；BLE 遥控器需处于可发现/配对模式。

## 预期行为

- 启动打印 `own address` 与 `mi-remote ready`，
  随后打印 `scan:` 候选行；连接成功后打印
  `OPEN ... name=...`。
- 按键时逐行打印 `input usage=KEYBOARD ...` 与
  十六进制数据，以及 `keys:` 行（如
  `keys: mods=0x00 ENTER(0x28)`）；遥控器
  断开后打印 `CLOSE` 并重新扫描。
- 无候选时每轮扫描后等待 `MI_REMOTE_RESCAN_DELAY_S`
  再扫。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/mi-remote
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

打开 BLE 遥控器并按键，观察串口 `input` 与
`keys:` 行。硬件未在自动化会话中烧录与观察，
行为状态为 `INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建
  0 个 `warning:`，`mi-remote.bin` 0x46c40 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 降级说明：本地 ESP-IDF v5.5.6 无 USB HID/UAC 设备
  栈（`components/usb/` 仅 Host 库，`esp_hid` 的设备
  侧仅 BLE/BT/NimBLE），参考实现依赖 TinyUSB 复合
  设备栈，未 vendored。故本实例为 **BLE HID 采集
  + 串口报告版**：不枚举为 USB 键盘/鼠标/麦克风；
  输入报告以文本形式输出供观察与按键映射调试。
