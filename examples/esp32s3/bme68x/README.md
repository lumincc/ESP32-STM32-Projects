# bme68x — ESP32-S3

## 目的

演示 BME680/BME688 四合一环境传感器经 I2C 读取芯片
ID、校准块与原始测量数据。

## 原理

本实例用 I2C master（`CONFIG_BME68X_I2C_FREQUENCY_HZ`
默认 100000 Hz）访问 BME68x。启动时读寄存器 0x60
（BME680 期望 0xD1、BME688 期望 0xD3），然后读
连续校准块 0x10–0x5F（80 字节：湿度、气体与
温压补偿），写寄存器 0x75（湿度使能）与 0x74
（温压气体测量使能 0x13）。主循环每
`CONFIG_BME68X_SAMPLE_INTERVAL_MS`（默认 1000 ms）
读状态 0x1F 与数据 0x33 起的 12 字节，并以
`read_u32le` 解出原始压力、温度、湿度与气体
数值。独立实现重写，参考 MIT 的
`mauriciobarroso/bme68x_lib`；上游 README 仅含
许可证、无接线说明，故 I2C 地址与寄存器依据
Bosch 数据手册核实。补偿公式与气体电阻换算
未实现，串口只报告原始值。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| I2C SDA | GPIO 8 | `CONFIG_BME68X_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_BME68X_SCL_GPIO` |
| VCC | 3.3 V | — |
| GND | GND | — |
| SDO | 接 VDD 或 GND | — |

I2C 地址由 SDO 决定：SDO 高为 0x77（默认，
`CONFIG_BME68X_ADDR` 119），SDO 低为 0x76
（`CONFIG_BME68X_ADDR` 118）。模组可用性未确认。

## 预期行为

烧录后串口打印 `Chip ID 0xD1`（或 0xD3）与
校准块前 8 字节，随后每 1 秒打印状态与原始
压力/温度/湿度/气体数值。原始值随环境变化，
补偿后的物理量未输出。

## 构建

```bash
cd examples/esp32s3/bme68x
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认芯片 ID 与校准块可读、原始数值随
温度/湿度变化；若 ID 不符，先查 SDO 与
`CONFIG_BME68X_ADDR`。

## 状态

构建 VERIFIED（Round 15）。硬件未烧录验证，记
INCONCLUSIVE；模组可用性未确认，补偿公式
未实现，未运行的验证明说未运行。
