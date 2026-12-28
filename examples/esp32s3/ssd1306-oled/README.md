# ssd1306-oled — ESP32-S3

## 目的

演示 SSD1306 OLED 显示屏通过 I2C 驱动并绘制图形。

## 原理

本实例直接用 ESP-IDF I2C master API 发送 SSD1306 命令和
数据帧，不依赖 LVGL。`init_display` 按数据手册发送初始化序列
（关屏、时钟、复用比、水平寻址、充电泵、对比度、开屏），
随后维护 128x64 的帧缓冲：`set_pixel` 按页组织像素，
`draw_framebuffer` 用命令 0x21/0x22 设定列与页范围，再以
控制字节 0x40 发送每页 128 字节。循环每 500 ms 刷新一次，
画边框与对角线，并切换中央 16x16 块的显示。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| SSD1306 VCC | 3.3 V | — |
| SSD1306 GND | GND | — |
| I2C SDA | GPIO 8 | `CONFIG_SSD1306_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_SSD1306_SCL_GPIO` |

I2C 地址默认 0x3C，可用 `CONFIG_SSD1306_I2C_ADDR` 改为
0x3D；频率默认 400000 Hz，尺寸默认 128x64。归属说明见
`NOTICE.md`。

## 预期行为

烧录后屏幕显示边框与对角线，中央方块每 500 ms 开关一次；
串口每 500 ms 打印 `Framebuffer refreshed, block=on/off`。

## 构建

```bash
cd examples/esp32s3/ssd1306-oled
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认屏幕图形与串口刷新日志周期一致；若模块地址是
0x3D，先改 `CONFIG_SSD1306_I2C_ADDR` 再烧录。

## 状态

构建 VERIFIED（Round 6）。屏幕显示未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
