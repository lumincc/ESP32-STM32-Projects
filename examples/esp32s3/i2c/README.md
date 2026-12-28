# i2c — ESP32-S3

## 目的

演示 I2C 总线扫描,打印发现的设备地址。

## 原理

使用 `driver/i2c_master.h` 的 I2C 主机驱动。`app_main` 用
`i2c_new_master_bus` 在 I2C_NUM_0 上创建总线(内部上拉、100
kHz),然后循环里用 `i2c_master_probe` 逐个探测地址 0x20 到
0x7F,发现响应就用 `ESP_LOGI` 打印地址,扫描完成后汇总。
关键参数:SDA 默认 GPIO 8,SCL 默认 GPIO 9,频率 100000 Hz,
扫描间隔 10000 ms,探测超时 50 ms。

## 接线

不需要外部器件即可构建和运行扫描;有 I2C 器件时按其手册接线。
无器件时扫描结果记 INCONCLUSIVE,不证明总线无器件。

| 信号 | 默认 | 可配置项 |
| --- | --- | --- |
| SDA | GPIO 8 | `CONFIG_I2C_SDA_GPIO` |
| SCL | GPIO 9 | `CONFIG_I2C_SCL_GPIO` |
| 频率 | 100000 Hz | `CONFIG_I2C_FREQUENCY_HZ` |
| 扫描间隔 | 10000 ms | `CONFIG_I2C_SCAN_INTERVAL_MS` |

器件的 SDA 接 GPIO 8,SCL 接 GPIO 9,GND 共地。用
`idf.py menuconfig` 在 *I2C Scan Configuration* 里改引脚、频率
或间隔,或直接编辑 `sdkconfig.defaults`。

## 预期行为

烧录后,每 10 秒打印一次扫描,例如:

```text
I (xxx) i2c_scan: Scanning 0x20-0x7F...
I (xxx) i2c_scan: Found device at 0x48
I (xxx) i2c_scan: Scan complete: 1 device(s) found
```

无器件时打印 `No devices found in 0x20-0x7F`。

## 构建

```bash
cd examples/esp32s3/i2c
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`,已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行:

```bash
idf.py flash monitor
```

验证:串口周期打印扫描结果;接上已知地址的器件时,地址应在
日志中出现。

## 状态

构建 VERIFIED(Round 3)。硬件扫描未烧录验证,记
INCONCLUSIVE,未运行的验证明说未运行。
