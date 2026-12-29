# usb-gamepad-servos

## 目的

把有线 USB HID 手柄的输入映射到 4 路舵机与 2 路继电器：手柄摇杆轴
驱动舵机，前两个按钮边沿翻转继电器。手柄通过 ESP32-S3 原生 USB
Host 口接入，程序按 HID 报告描述符通用解析，不绑定某一家手柄的
固定字节布局。

## 原理

- USB Host 库只安装在根端口（`peripheral_map = BIT(0)`），不支持
  Hub；一次只处理一台设备，第二个设备在忙碌时被忽略。
- 设备枚举后打开设备并取完整配置描述符，遍历 `wTotalLength`
  寻找类 0x03（HID）接口下、中断 IN 端点（`bmAttributes & 0x03
  == 0x03` 且地址带 IN 位）。
- 用控制传输 `GET_DESCRIPTOR` 先取 HID 描述符（类型 0x21），从
  其描述符列表中找出报告描述符（类型 0x22）的长度，再取报告
  描述符。
- 报告描述符解析器处理 short item：全局项（Usage Page、Logical
  Min/Max、Report Size/Count、Report ID）、本地项（Usage）与主项
  （Input/Output/Feature/Collection）。Input 字段按位偏移记录：
  Usage Page 0x09（Button）记为按钮位，Usage Page 0x01（Generic
  Desktop）的 X/Y/Z/Rx/Ry/Rz/Slider/Hat switch 记为轴；constant
  填充位只推进偏移。报告 ID 存在时，解码前先校验首字节。
- 轴原始值按 Logical Min/Max 归一化到 0.0–1.0，映射到舵机脉宽
  （默认 1000–2000 µs）；前四个轴依次驱动舵机 0–3，变化超过
  0.002 才更新 LEDC，占空比由 50 Hz、14 位分辨率换算。
- 第一个与第二个按钮的上跳沿翻转继电器 1 与继电器 2；极性由
  `USB_GAMEPAD_RELAY_ACTIVE_HIGH` 决定。
- 舵机共用 LEDC_TIMER_0（50 Hz、14 位），上电时居中 1500 µs。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| USB Host D+/D- | GPIO 19 / GPIO 20 | ESP32-S3 原生 USB 口，焊 USB-A 母座并给手柄供电 5 V |
| 舵机 0（轴 0） | GPIO 4 | `USB_GAMEPAD_SERVO0_GPIO` |
| 舵机 1（轴 1） | GPIO 5 | `USB_GAMEPAD_SERVO1_GPIO` |
| 舵机 2（轴 2） | GPIO 6 | `USB_GAMEPAD_SERVO2_GPIO` |
| 舵机 3（轴 3） | GPIO 7 | `USB_GAMEPAD_SERVO3_GPIO` |
| 继电器 1（按钮 0） | GPIO 17 | `USB_GAMEPAD_RELAY1_GPIO` |
| 继电器 2（按钮 1） | GPIO 18 | `USB_GAMEPAD_RELAY2_GPIO` |

舵机与继电器负载用独立电源，电源地与 ESP32-S3 共地。

## 预期行为

- 启动后打印 `usb-gamepad-servos ready: plug in a USB HID gamepad`，
  舵机居中，继电器关闭。
- 插入手柄后依次打印设备打开、HID 报告描述符解析结果
  （`HID map: N axes, M buttons, report_len L`）与
  `HID streaming on iface ...`。
- 移动摇杆时对应舵机跟随；按下/松开按钮时继电器翻转并打印
  `relay N ON/OFF`。
- 拔出手柄后打印 `HID device gone`，状态复位；重新插入可再次
  建立连接。开启 `USB_GAMEPAD_LOG_REPORTS` 时每份报告都会打印。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/usb-gamepad-servos
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

插入 USB HID 手柄，观察串口日志出现 `HID map` 与
`HID streaming`，摇杆驱动舵机、按钮翻转继电器。硬件未在自动
化会话中烧录与观察，行为状态为 `INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，0 个 `warning:`，
  `usb-gamepad-servos.bin` 0x38d20 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 限制：仅根端口、无 Hub 支持、单设备；只解码报告描述符中
  声明的通用轴与按钮，厂商私有布局不在支持范围；超过 4 个轴
  与 2 个按钮的字段被忽略。
