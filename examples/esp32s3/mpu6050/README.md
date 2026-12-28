# mpu6050 — ESP32-S3

## 目的

演示单颗 MPU6050 六轴传感器经 I2C 读取，并以互补滤波输出 Roll/Pitch。

## 原理

使用 ESP-IDF I2C master API 以 400 kHz 访问 MPU6050：先读
WHO_AM_I（0x75，应为 0x68）验证器件，写电源管理、采样率、
加速度与陀螺量程寄存器（±2 g、±250 deg/s）。启动时取
200 个陀螺样本求零偏均值并扣除。之后以 100 Hz 读 0x3B
起的 14 字节（加速度、温度、陀螺），用 `atan2f` 从加速度
算静态角度，再用互补滤波（alpha=0.98）融合陀螺积分；
每 500 ms 打印 Roll/Pitch 与温度。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| MPU6050 VCC | 3.3 V | — |
| MPU6050 GND | GND | — |
| I2C SDA | GPIO 8 | `CONFIG_MPU6050_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_MPU6050_SCL_GPIO` |
| I2C 地址 | 0x68 | `CONFIG_MPU6050_I2C_ADDR`（AD0 高为 0x69） |

标定参数（采样率、标定样本数）可用 Kconfig 修改。

## 预期行为

烧录后串口打印 `WHO_AM_I=0x68`、陀螺零偏，然后每 500 ms
打印一次，例如：

```text
I (xxx) mpu6050: roll 0.3 pitch -0.2 temp 24.5 C (ax 0.01 ay 0.02 az 1.00)
```

静止时 Roll/Pitch 应接近 0。

## 构建

```bash
cd examples/esp32s3/mpu6050
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认 WHO_AM_I、标定零偏与静止 Roll/Pitch 输出；倾斜
板子时角度随之变化。

## 状态

构建 VERIFIED（Round 6）。硬件读数未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
