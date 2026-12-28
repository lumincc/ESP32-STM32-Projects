# hub75 — ESP32-S3

## 目的

演示 HUB75 LED 矩阵驱动：128×64 面板经 LCD_CAM i80
总线与 GDMA 刷新。

## 原理

使用 ESP-IDF 的 `esp_lcd_new_i80_bus`（LCD_CAM i80
底层，含 GDMA）配置 16 条数据线、CLK 与 LAT，并以
10 MHz 像素时钟发送帧缓冲。面板以 1-bit 像素组织；
主循环每 500 ms 绘制一个网格图案。刷新率目标约
488 Hz（64 行 × 每行约 32 us 的扫描周期）。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| HUB75 VCC | 5 V 独立供电 | — |
| HUB75 GND | GND | — |
| CLK | GPIO 8 | `CONFIG_HUB75_CLK_GPIO` |
| LAT | GPIO 9 | `CONFIG_HUB75_LAT_GPIO` |
| OE | GPIO 10 | `CONFIG_HUB75_OE_GPIO` |
| DATA0 | GPIO 11 | `CONFIG_HUB75_DATA0_GPIO`（DATA1..15 依次 +1） |

像素时钟默认 10000000 Hz，刷新间隔默认 500 ms。
面板必须 5 V 独立供电，ESP32-S3 只提供逻辑信号。

## 预期行为

烧录后矩阵显示网格图案并每 500 ms 变化一次相位；
串口打印 `Frame N drawn`。

## 构建

```bash
cd examples/esp32s3/hub75
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认矩阵亮点与串口帧日志一致；测刷新率
时观察闪烁。

## 状态

构建 VERIFIED（Round 11）。硬件显示未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
