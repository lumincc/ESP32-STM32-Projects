# rgbmeter — ESP32-S3

## 目的

演示 VEML6040 颜色传感器通过 I2C 读取 RGBW 通道，
并用 SSD1306 OLED 显示四通道条形图，同时与参考值对比。

## 原理

VEML6040 与 SSD1306 共用一条 I2C 总线
（`CONFIG_RGBMETER_I2C_FREQUENCY_HZ` 默认 100000 Hz）。
`veml_init` 写寄存器 0x00（ALS 使能）、0x01（积分时间
`CONFIG_RGBMETER_IT`，默认 5，对应 240 ms）和 0x03
（关省电模式），等待一次积分时长后采样。
`reg_read16` 用 `i2c_master_transmit_receive` 按寄存器
地址读 2 字节并按 LSB 在先组装 16 位值：白色
0x04/0x05、红色 0x06/0x07、绿色 0x08/0x09、蓝色
0x0A/0x0B。`oled_init` 发送 SSD1306 初始化序列，
`oled_draw_bars` 把四通道值按最大值归一化画成四行
条形图并按页刷新。串口每
`CONFIG_RGBMETER_SAMPLE_INTERVAL_MS`（默认 1000 ms）
打印实测值、参考值（`CONFIG_RGBMETER_REF_*`，默认
均为 1000）和每个通道的百分比偏差。
独立实现重写，参考 MIT 的 `elutsk/RGBmeter` 结构，
不使用 BME68x，可选部分未实现。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| I2C SDA | GPIO 8 | `CONFIG_RGBMETER_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_RGBMETER_SCL_GPIO` |
| VEML6040 VCC | 3.3 V | — |
| VEML6040 GND | GND | — |
| SSD1306 VCC | 3.3 V | — |
| SSD1306 GND | GND | — |

VEML6040 地址默认 0x10（`CONFIG_RGBMETER_VEML6040_ADDR`
16），SSD1306 地址默认 0x3C（`CONFIG_RGBMETER_SSD1306_ADDR`
60）。两个器件并联同一总线。

## 预期行为

烧录后串口每 1 秒打印一行 `RGBW W=... R=... G=...
B=... | ref ... | diff % ...`；OLED 显示四行条形图，
条长按最大值归一化。遮挡或移动光源时条长与数值
随之变化；参考值默认 1000 时偏差百分比一般不为 0。

## 构建

```bash
cd examples/esp32s3/rgbmeter
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：遮挡与暴露光源时确认串口数值与 OLED 条长
同步变化，并核对参考值偏差计算。若要校准，
改 `CONFIG_RGBMETER_REF_*` 后重新烧录。

## 状态

构建 VERIFIED（Round 12）。硬件未烧录验证，记
INCONCLUSIVE；VEML6040 模组可用性未确认，
未运行的验证明说未运行。
