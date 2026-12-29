# usb-kbd-monitor

## 目的

把有线 USB 键盘的 8 字节 boot 协议 HID 报告解码为可读按键名，
只输出到串口监视器：按下的修饰键组合与普通键名在报告变化时打印，
无其他输出面。

## 原理

- USB Host 库只安装在根端口（`peripheral_map = BIT(0)`），不支持
  Hub；一次只处理一台设备，第二个设备在忙碌时被忽略。客户端用
  `usb_host_client_register`（`max_num_event_msg = 3`，异步回调）
  注册，状态机 `ST_IDLE -> ST_GET_HID_DESC -> ST_GET_REPORT_DESC
  -> ST_STREAMING`。
- 设备插入后打开设备并取完整配置描述符，遍历 `wTotalLength`
  寻找类 0x03（HID）接口下、中断 IN 端点（`bmAttributes & 0x03
  == 0x03` 且地址带 IN 位）。用控制传输 `GET_DESCRIPTOR`（类型
  0x21）取 HID 描述符，从其描述符列表中找到报告描述符（类型
  0x22）的长度，再取一次报告描述符只记录长度，不做解析；随后
  认领接口并以端点最大包长循环提交中断 IN 传输。
- boot 协议报告固定 8 字节：第 0 字节为修饰键位图（bit 0 左
  Ctrl、1 左 Shift、2 左 Alt、3 左 GUI、4 右 Ctrl、5 右 Shift、
  6 右 Alt、7 右 GUI），第 1 字节保留，字节 2–7 为 6 个键槽，
  0 表示无键。按键码是 HID Usage Page 0x07 的 Usage ID，用查
  表映射为键名，未知码打印为 `0xNN` 十六进制。
- 变化检测：每份报告解码为 `modifiers` 加 6 个键槽，与上一份
  报告逐字节比较。修饰键或任一键槽变化时才打印，重复的相同
  报告（按键保持时键盘的重复发送）被抑制。保留字节不参与
  比较。打印一行可读状态，如 `keys: LCTRL+LSHIFT A B`，无任何
  按键时打印 `keys: (none)`；开启 `KBD_MONITOR_LOG_RAW` 时另
  打印 8 个原始字节的十六进制行。拔出设备时释放接口并回到
  `ST_IDLE`。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| USB Host D-/D+ | 板载原生 USB 口 | 无（内部 OTG） |

ESP32-S3 原生 USB 口，焊 USB-A 母座并给键盘供电 5 V。Host
库驱动内部 OTG 控制器，数据线引脚由硬件固定，无需配置。
键盘之外不需要其他外部器件。

## 预期行为

- 启动后打印 `usb-kbd-monitor ready: plug in a USB HID keyboard`。
- 插入键盘后依次打印设备打开、HID 描述符长度、报告描述符
  长度与 `HID streaming on iface ...`。
- 按键时打印变化行，例如：

  ```text
  I (123) usb-kbd-monitor: keys: LCTRL+LSHIFT A
  I (123) usb-kbd-monitor: raw: 03 00 04 00 00 00 00 00
  ```

  松开全部按键时打印 `keys: (none)`。按键保持不动时不会重复
  打印。拔出键盘后打印 `HID device gone`，重新插入可再次建立
  连接。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/usb-kbd-monitor
idf.py fullclean
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

插入 USB 键盘，按下组合键，观察串口日志出现 `keys:` 与
`raw:` 行，松开后出现 `keys: (none)`。可用
`tools/serial-echo-check.py` 检查回显。硬件未在自动化会话中
烧录与观察，行为状态为 `INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，0 个 `warning:`，
  `usb-kbd-monitor.bin` 0x38790 字节，即 231312 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 限制：仅根端口、无 Hub 支持、单设备；只解码 8 字节 boot
  协议报告，不解析报告描述符的非 boot 布局；带 Report ID 的
  键盘报告按前 8 字节处理；超过 6 个同时按下的键按键盘自身
  的处理方式呈现。
