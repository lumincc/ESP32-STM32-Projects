# ds3231 — ESP32-S3

## 目的

演示 DS3231 RTC 经 I2C 的时间读写、双闹钟、方波、32 kHz
输出、温度与校准读取。

## 原理

DS3231 用 BCD 寄存器：0x00-0x06 为秒到年，0x08 控制，
0x0A 状态，0x0D 温度，0x0E/0x10 两组闹钟，0x2A 数字
校准。启动时把方波设为 1 Hz（IN1 低，RS1/RS0=11）、
关闭 32 kHz 输出，写双闹钟（Alarm1 每分钟、Alarm2 每
30 秒），然后每 1 秒读时间与温度。温度按 12 位有符号
值除以 16 换算。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| DS3231 VCC | 3.3 V | — |
| DS3231 GND | GND | — |
| I2C SDA | GPIO 8 | `CONFIG_DS3231_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_DS3231_SCL_GPIO` |
| I2C 地址 | 0x68 | `CONFIG_DS3231_I2C_ADDR` |

I2C 频率默认 100000 Hz，打印间隔默认 1000 ms。方波与
32 kHz 输出在 IN1/OUT 引脚上。

## 预期行为

烧录后串口每秒打印一次，例如：

```text
I (xxx) ds3231: 2026-12-28 20:32:10 weekday 1
I (xxx) ds3231: Temperature 24.5 C
```

## 构建

```bash
cd examples/esp32s3/ds3231
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认时间、温度打印；若时间错误，先用写时间
（0x00-0x06）校准。方波可用示波器或 GPIO 逻辑分析
确认 1 Hz。

## 状态

构建 VERIFIED（Round 8）。硬件读数未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
