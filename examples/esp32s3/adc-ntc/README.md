# adc-ntc — ESP32-S3

## 目的

演示 NTC 温度传感器经 ADC 分压读取并以 Steinhart-Hart
公式换算温度。

## 原理

NTC 10 kΩ 与固定电阻 10 kΩ 组成分压，中间节点接
GPIO 2（ADC1 通道 1，12 dB 衰减；ESP-IDF 5.5 将原 11 dB
设置废弃并等同 12 dB）。`adc_oneshot_read`
读原始值，校准方案（曲线/直线拟合）换算为电压；再用
`R = R_fixed * V / (1 - V)` 求 NTC 电阻，用
`1/T = 1/T0 + ln(R/R0)/B`（B=3950，T0=25 °C）求温度。
每 1 秒打印一次。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| NTC 10 kΩ 一端 | 3.3 V | — |
| NTC 其它端 | GPIO 2 | `CONFIG_ADC_NTC_GPIO` |
| 固定电阻 10 kΩ | GPIO 2 与 GND | — |

衰减默认 12 dB（`CONFIG_ADC_NTC_ATTEN_DB`，等同原 11 dB
设置），采样周期默认 1000 ms。

## 预期行为

烧录后串口每秒打印一次，例如：

```text
I (xxx) adc_ntc: GPIO 2: raw 2048, 1650 mV, temp 25.0 C
```

## 构建

```bash
cd examples/esp32s3/adc-ntc
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认温度读数与环境温度大致相符；加热或冷却
NTC 时温度随之变化。

## 状态

构建 VERIFIED（Round 8）。硬件读数未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
