# st7735-menu — ESP32-S3

## 目的

演示 ST7735 SPI 128×128 显示屏的双页菜单：按钮切换双页，
开关切换深/浅模式。

## 原理

裸 SPI 驱动（不依赖 LVGL）：DC 引脚区分命令与数据，
SPI2 以 10 MHz 发送 ST7735 命令（睡眠关闭、RGB565、
窗口 0x2A/0x2B、电源寄存器、显示开启）和像素数据
（0x2D）。`draw_page` 以全屏填充 + 边框表示当前页
与模式。GPIO 1 按钮按下切换页，GPIO 2 开关电平切换
深/浅模式。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| ST7735 VCC | 3.3 V | — |
| ST7735 GND | GND | — |
| SPI SCK | GPIO 12 | `CONFIG_ST7735_SCK_GPIO` |
| SPI MOSI | GPIO 11 | `CONFIG_ST7735_MOSI_GPIO` |
| SPI CS | GPIO 10 | `CONFIG_ST7735_CS_GPIO` |
| LCD DC | GPIO 8 | `CONFIG_ST7735_DC_GPIO` |
| LCD RST | GPIO 9 | `CONFIG_ST7735_RST_GPIO` |
| 按钮 | GPIO 1 | `CONFIG_ST7735_BUTTON_GPIO` |
| 开关 | GPIO 2 | `CONFIG_ST7735_SWITCH_GPIO` |

SPI 时钟默认 10000000 Hz。按钮与开关默认上拉。

## 预期行为

烧录后屏幕显示第一页（浅色）；按按钮切换到第二页；
拨动开关切换深色模式。串口打印 `Page N (light/dark mode)`。

## 构建

```bash
cd examples/esp32s3/st7735-menu
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认屏幕填充与边框、按钮切换页、开关切换模式。

## 状态

构建 VERIFIED（Round 10）。硬件显示未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
