# dht20 — ESP32-S3

## 目的

演示 DHT20 温湿度传感器经 I2C 读取并周期打印。

## 原理

DHT20 是 I2C 传感器，7 位地址 0x68。`dht20_read` 先发送
触发字节 0x2C，等待 100 ms，再读 6 字节：前 2 字节为湿度
原始值，后 2 字节为温度原始值，最后 2 字节 CRC。换算：
湿度 = raw/65535*100，温度 = raw/65535*200-50。采样任务
每 2 秒读一次并打印结果。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| DHT20 VCC | 3.3 V | — |
| DHT20 GND | GND | — |
| I2C SDA | GPIO 8 | `CONFIG_DHT20_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_DHT20_SCL_GPIO` |
| I2C 地址 | 0x68 | `CONFIG_DHT20_I2C_ADDR` |

I2C 频率默认 100000 Hz，采样周期默认 2000 ms。

## 预期行为

烧录后串口每 2 秒打印一次，例如：

```text
I (xxx) dht20: DHT20: humidity 45.0%, temp 24.0 C
```

## 构建

```bash
cd examples/esp32s3/dht20
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：串口确认温湿度读数周期与格式，并与环境实际温湿度
大致相符。

## 状态

构建 VERIFIED（Round 7）。硬件读数未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
