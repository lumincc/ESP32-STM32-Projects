# tmag3001 — ESP32-S3

## 目的

演示单颗 TMAG3001 三轴磁传感器经 I2C 以 400 kHz 读取，并输出三轴磁场、温度与基础姿态估计（X/Y 航向、磁场幅值）。

## 原理

使用 ESP-IDF I2C master API 以 400 kHz 访问 TMAG3001，7 位地址默认 0x03（ADDR 引脚低，ADDR 高为 0x04）。寄存器写入先发寄存器地址字节再发数据字节；读操作经 repeated start 先发寄存器地址字节再读数据字节，每个数据块都从块的首字节开始读，无需自动递增。

寄存器访问形状：单字节写 `reg_write(reg, value)`（发 2 字节）、通用读 `reg_read(reg, data, len)`（先发 1 字节寄存器地址，再读 `len` 字节）。`read_reading()` 轮询状态寄存器 0x0A 的 bit 7（数据就绪），最长等 200 ms，然后依次读 X（0x02）、Y（0x04）、Z（0x06）与温度（0x08）四个 2 字节大端有符号块，最后再读一次 0x0A 清除数据就绪标志；状态 bit 6 记录磁饱和标志。`measurement_config()` 由 Kconfig 的平均值位（bits 7:6）、输出数据率位（bits 5:4）与连续测量模式（bits 2:0 = 0x03）拼出测量配置字节。

**寄存器表**

| 寄存器 | 用途 |
| --- | --- |
| 0x00 | 设备配置（bit 7 = 写入软件复位，bit 6 = 温度传感器使能） |
| 0x01 | 测量配置（bits 7:6 平均值、bits 5:4 输出数据率、bit 3 磁强度补偿、bits 2:0 测量模式；0x00 空闲、0x01 单次、0x03 连续） |
| 0x02 | 磁场 X，2 字节有符号大端 |
| 0x04 | 磁场 Y，2 字节有符号大端 |
| 0x06 | 磁场 Z，2 字节有符号大端 |
| 0x08 | 温度，2 字节有符号大端 |
| 0x0A | 状态（bit 7 数据就绪、bit 6 磁饱和、bit 4 温度数据就绪） |
| 0x0B | 诊断 |

**初始化序列**

1. 写 0x00 = 0x80（软件复位），等待 10 ms。
2. 写 0x00 = 0x40（使能温度传感器）。
3. 写 0x01 = `measurement_config()`（连续测量，默认输出数据率 10 Hz、无平均值，除非 Kconfig 配置了平均值/数据率）。

**换算**

磁场：`磁场 (mT) = raw_counts * 0.0625`（1 LSB = 0.0625 mT，16 位有符号大端 `(int16_t)(high << 8 | low)`）。温度：`(int16_t)(high << 8 | low) * 0.0625 °C`，0 °C 偏移（raw 0 = 0 °C）。航向：`heading = atan2f(y_mt, x_mt)` 换算为度并归一化到 [0, 360)。磁场幅值：`magnitude = sqrtf(x^2 + y^2 + z^2)`，单位 mT。

这是单传感器基础版本：只做 X/Y 航向与磁场幅值，不做 6DOF 求解，不接第二颗传感器。主循环以 `CONFIG_TMAG3001_POLL_MS`（默认 200 ms）间隔打印原始计数与换算值，饱和标志置位时额外打印警告。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| TMAG3001 VCC | 3.3 V | — |
| TMAG3001 GND | GND | — |
| I2C SDA | GPIO 8 | `CONFIG_TMAG3001_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_TMAG3001_SCL_GPIO` |
| I2C 地址 | 0x03 | `CONFIG_TMAG3001_I2C_ADDR`（ADDR 引脚高为 0x04） |

## 预期行为

烧录后串口周期性打印三轴磁场、原始计数、航向、磁场幅值与温度，例如：

```text
I (xxx) tmag3001: x=0.312 mT y=-0.125 mT z=0.438 mT | raw x=5 y=-2 z=7 | heading=338.0 deg mag=0.555 mT temp=24.50 C
```

磁饱和标志置位时另打印 `Magnetic saturation flag set` 警告。读取超时或总线错误时打印 `TMAG3001 read failed` 并跳过本轮。

## 构建

```bash
cd examples/esp32s3/tmag3001
source ~/esp/esp-idf/export.sh
idf.py fullclean
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认串口周期打印三轴磁场与温度，航向随传感器旋转变化，磁场幅值量级与环境磁场一致；饱和时出现警告行。

## 状态

构建 VERIFIED（`idf.py fullclean` 后 `idf.py build`，退出码 0，`warning:` 出现 0 次）。`tmag3001.bin` 大小 0x2e1a0 字节（189312 字节）。硬件行为 INCONCLUSIVE：未烧录、未运行硬件验证。
