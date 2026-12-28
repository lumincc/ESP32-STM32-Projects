# lsm6dsox-ble — ESP32-S3

## 目的

演示 LSM6DSOX 可穿戴 IMU 经 I2C 读取并以 BLE GATT 通知发布姿态。

## 原理

I2C 读 WHO_AM_I（0x0F，应为 0x70），配置 CTRL1-4
开启加速度与陀螺。采样任务读 12 字节加速度/陀螺，
用 Madgwick 姿态滤波积分四元数并换算 Roll/Pitch/Yaw；
再用 CRC-16（多项式 0xA001）校验姿态载荷。BLE 用
NimBLE：服务 UUID 0x1234、特征 UUID 0x5678，
Read + Notify，订阅后每 100 ms 发送一次。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| LSM6DSOX VCC | 3.3 V | — |
| LSM6DSOX GND | GND | — |
| I2C SDA | GPIO 8 | `CONFIG_LSM6DSOX_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_LSM6DSOX_SCL_GPIO` |
| INT1 | GPIO 10 | `CONFIG_LSM6DSOX_INT_GPIO`（可选） |
| I2C 地址 | 0x44 | `CONFIG_LSM6DSOX_I2C_ADDR` |

I2C 频率默认 400000 Hz，采样间隔默认 100 ms。

## 预期行为

烧录后串口每 100 ms 打印一次，例如：

```text
I (xxx) lsm6dsox_ble: roll=0.2,pitch=-0.1,yaw=0.0,crc=1234
```

BLE 扫描工具能看到 `lane-esp32-lsm6dsox` 广播；连接后
读取特征 0x5678 或订阅通知。

## 构建

```bash
cd examples/esp32s3/lsm6dsox-ble
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认 WHO_AM_I、姿态读数周期与 BLE 通知。

## 状态

构建 VERIFIED（Round 11）。硬件读数与 BLE 通知未烧录
验证，记 INCONCLUSIVE，未运行的验证明说未运行。
