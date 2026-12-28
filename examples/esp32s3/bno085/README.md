# bno085 — ESP32-S3

## 目的

演示 BNO085 九轴 IMU 经 I2C 读取芯片 ID、页 ID 与
传感器 Hub 状态。

## 原理

BNO085 用 I2C 寄存器：0x00 芯片 ID（应为 0x0F），
0x07 页 ID，0x3E Sensor Hub。启动时复位 GPIO 2，
读芯片 ID 与页 ID，随后每 1 秒读 Sensor Hub 并打印
INT 引脚电平。ADS1115 前端与 3D 仪表为可选，
本实例不包含。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| BNO085 VCC | 3.3 V | — |
| BNO085 GND | GND | — |
| I2C SDA | GPIO 5 | `CONFIG_BNO085_SDA_GPIO` |
| I2C SCL | GPIO 6 | `CONFIG_BNO085_SCL_GPIO` |
| INT | GPIO 1 | `CONFIG_BNO085_INT_GPIO` |
| RST | GPIO 2 | `CONFIG_BNO085_RST_GPIO` |
| I2C 地址 | 0x4A | `CONFIG_BNO085_I2C_ADDR` |

I2C 频率默认 400000 Hz，打印间隔默认 1000 ms。

## 预期行为

烧录后串口打印 `BNO085 chip ID 0x0F`、页 ID，随后每
1 秒打印 Sensor Hub 与 INT 电平。

## 构建

```bash
cd examples/esp32s3/bno085
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认芯片 ID 为 0x0F、Sensor Hub 读数周期正常。

## 状态

构建 VERIFIED（Round 10）。硬件读数未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
