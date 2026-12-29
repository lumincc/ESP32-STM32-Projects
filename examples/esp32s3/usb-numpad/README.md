# usb-numpad — ESP32-S3

## 目的

演示 17 键 USB 数字小键盘的 GPIO 矩阵扫描与每键
WS2812B LED 指示，并以 NKRO 报告模型记录按键状态。

## 原理

本实例以纯 C 实现 5 行 × 4 列 GPIO 矩阵扫描（行
输出、列上拉输入），每轮逐行拉高后读列电平，
低电平即按键按下；状态变化时打印按键与
NKRO 报告（17 位按键位图，3 字节），并以 RMT
TX 驱动 WS2812B LED 链（10 MHz 分辨率、G/R/B
MSB 先、50 us 复位），按下键亮绿、未按下熄灭。

### TinyUSB 降级说明

本地 ESP-IDF 为 v5.5.6，`components/usb/` 仅含
USB Host Library，没有 TinyUSB 设备栈（候选
`Ryuk846/esp32s3-usb-numpad` 要求 ESP-IDF v6.0.2）。
本实例因此降级为 NKRO 基础版：只做矩阵扫描、
NKRO 报告计算与 LED 驱动，USB HID 设备端点
未实现；串口打印的 NKRO 报告即 HID 报告模型。
不升级工具链。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| 行 GPIO | 1–5 | `CONFIG_USB_NUMPAD_ROW0..4_GPIO` |
| 列 GPIO | 6–8 | `CONFIG_USB_NUMPAD_COL0..2_GPIO` |
| LED GPIO | 38 | `CONFIG_USB_NUMPAD_LED_GPIO` |
| 扫描间隔 | 10 ms | `CONFIG_USB_NUMPAD_SCAN_MS` |
| LED 亮度 | 64 | `CONFIG_USB_NUMPAD_LED_BRIGHTNESS` |

矩阵为 5×4 共 20 个位置，其中 17 个为有效
按键；`keycode_map` 中的 0 表示无效位置。
行扫描每行拉高 1 ms 后读列，低电平判按下。

### 故障排查

- 无按键日志：查行/列接线与上拉；低电平
  才判按下，行拉高 1 ms 后读列。
- LED 不亮：查 DIN GPIO 38 与 5 V 供电；
  LED 链顺序须与矩阵按键顺序一致。
- 无 USB HID：预期如此——ESP-IDF 5.5.6
  无 TinyUSB 设备栈，报告只打印到串口。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| 矩阵行 0–4 | GPIO 1–5 | `CONFIG_USB_NUMPAD_ROW*_GPIO` |
| 矩阵列 0–2 | GPIO 6–8 | `CONFIG_USB_NUMPAD_COL*_GPIO` |
| WS2812B DIN | GPIO 38 | `CONFIG_USB_NUMPAD_LED_GPIO` |
| WS2812B VCC | 5 V | — |
| WS2812B GND | GND | — |

硬件可用性未确认，硬件状态记 INCONCLUSIVE。

### 接线要点

- 行输出拉高后读列；列上拉输入，低电平
  判按下。LED 链需 5 V 供电，GND 共地。
- USB HID 未实现；本实例只做扫描与 LED。

## 预期行为

烧录后串口打印矩阵与 LED 配置；按下按键时
打印 `Key ... pressed` 与 `NKRO report: ...`，
对应 LED 亮绿。

### 预期输出示例

```text
USB numpad (NKRO base, no USB device stack in ESP-IDF 5.5.6): rows 1 2 3 4 5, cols 6 7 8, LED GPIO 38
Key 7 (row 0, col 0) pressed
NKRO report: 01 00 00
```

## 构建

```bash
cd examples/esp32s3/usb-numpad
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：按下按键，确认串口 `Key ... pressed`、
`NKRO report` 与对应 LED 亮绿。

### 验证要点

- 启动行确认行/列/LED 引脚；按下时
  打印按键与 NKRO 报告。
- LED 亮绿与按键对应；无 USB HID
  属预期（TinyUSB 未实现）。

## 状态

构建 VERIFIED（Round 36，`usb_numpad.bin` 0x30090
字节，0 warnings）。硬件未烧录验证，记
INCONCLUSIVE；TinyUSB HID 设备栈在 ESP-IDF
5.5.6 不可用，实例降级为 NKRO 基础版，
未运行的验证明说未运行。
