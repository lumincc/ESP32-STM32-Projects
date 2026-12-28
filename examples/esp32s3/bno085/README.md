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

### 关键参数与调优

- 复位序列：RST 拉低 10 ms 后抬高，再等待
  100 ms；随后读芯片 ID，再写页 ID 0x00 并
  回读验证。
- `reg_read` 用 `i2c_master_transmit_receive`
  以寄存器地址读 1 字节；`reg_write` 以
  2 字节（寄存器 + 值）写。
- Sensor Hub（0x3E）只读 1 字节状态；本实例
  不解析 Sensor Hub 内部数据包、不配置
  传感器 Hub 报告模式。
- `CONFIG_BNO085_PRINT_INTERVAL_MS`（默认 1000）
  是状态打印周期，不是数据采样率；INT
  引脚只读电平，不做中断触发。
- 400 kHz I2C 下若读失败，先降到 100 kHz
  排除时序问题，再查地址（应为 0x4A）。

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
地址为 7 位 0x4A（十进制 74）；RST/INT
定义须与板上标注一致。

## 预期行为

烧录后串口打印 `BNO085 chip ID 0x0F`、页 ID，随后每
1 秒打印 Sensor Hub 与 INT 电平。

### 故障排查

- 芯片 ID 不是 0x0F：先确认复位脉冲已执行，
  再查地址 0x4A 与 SDA/SCL 接线；400 kHz
  读失败时先降到 100 kHz。
- Sensor Hub 读失败：查 RST 时序是否被
  中断；本实例只读 0x3E 单字节，值异常
  时先确认页 ID 已写为 0x00。
- INT 电平恒定：INT 只读电平，本实例不
  配置 Sensor Hub 报告；恒定电平不代表
  器件失效。
- 无打印：查 `CONFIG_BNO085_PRINT_INTERVAL_MS`
  与 I2C 总线是否被其他器件占用。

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

构建 VERIFIED（Round 10；Round 14 仅深化文档）。
硬件读数未烧录验证，记 INCONCLUSIVE，
未运行的验证明说未运行。
