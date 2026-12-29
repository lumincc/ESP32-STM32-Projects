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

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_ADC_NTC_GPIO` | 2 | ADC1 通道 1；范围 ENV_GPIO_IN_RANGE_MAX |
| `CONFIG_ADC_NTC_ATTEN_DB` | 12 | 范围 0–12；ESP-IDF 5.5 将 11 dB 等同 12 dB |
| `CONFIG_ADC_NTC_INTERVAL_MS` | 1000 | 范围 100–60000 |
| 参考电压 | 3300 mV | 未校准时按 12 位原始值线性换算 |
| 固定电阻 / R0 | 10000 Ω | 分压与 25 °C 参考电阻 |
| B 系数 | 3950 | Steinhart-Hart |

### 校准与换算

- `calibration_init` 先试曲线拟合，失败再试
  直线拟合；两者都失败打印
  `eFuse not burnt, skip software calibration`，
  改用线性换算。
- `voltage_to_temp_c`：电压 ≤ 0 或 ≥ 1 时
  返回 −999；否则求 NTC 电阻，再用
  `1/T = 1/T0 + ln(R/R0)/B` 求温度。

### 故障排查

- 温度恒为 −999：电压越界（≤ 0 或 ≥ 1）；
  查分压接线与固定电阻。
- 读数与环境不符：确认 NTC 为 10 kΩ
  B=3950 型号；B 系数不匹配时读数
  系统性偏差。
- 未校准打印警告：eFuse 未烧录时改用
  线性换算，精度略低。

### 换算语义与边界

- 未校准时电压为 `(raw * 3300) / ((1 << 12)
  - 1)` 的整数除法（12 位满量程 4095）；
  校准时先把 `voltage_mv` 置 0 再调
  `adc_cali_raw_to_voltage`。启动日志仍
  打印 `11 dB` 字样，但实际衰减为
  `ADC_ATTEN_DB_12`，`CONFIG_ADC_NTC_ATTEN_DB`
  只作记录，不参与配置。
- `voltage_to_temp_c` 把 `v = voltage_mv /
  3300` 归一化，`v <= 0` 或 `v >= 1` 返回
  −999；其余用 `R_FIXED_OHM * v / (1 - v)`
  求 NTC 电阻，再以 `T0_K = 298.15` 与
  `B_COEFF = 3950` 换算。`calibration_init`
  先试曲线拟合（带 `chan`），失败再试
  直线拟合（无 `chan`）；两者都失败时
  `handle` 为 `NULL`，`calibrated` 为
  `false` 并打印 eFuse 警告。
- 通道与单位固定为 `ADC_UNIT_1` /
  `ADC_CHANNEL_1`（GPIO 2）；`bitwidth`
  用 `ADC_BITWIDTH_DEFAULT`。读失败直接
  `ESP_ERROR_CHECK` 中止，无重试。

### 初始化与读数语义与边界

- `app_main` 先 `adc_oneshot_new_unit` 与
  `adc_oneshot_config_channel`（`ADC_ATTEN_DB_12`、
  `ADC_BITWIDTH_DEFAULT`），再
  `calibration_init`；启动日志打印
  `11 dB` 字样，但实际衰减为 12 dB。
- `calibration_init` 先试曲线拟合（带
  `chan`），失败再试直线拟合（无
  `chan`）；两者都失败时 `handle` 为
  `NULL`，`calibrated` 为 `false` 并打印
  eFuse 警告；`*out_handle` 仍被写入。
- 主循环先 `adc_oneshot_read`；未校准时
  用 `(raw * 3300) / ((1 << 12) - 1)` 的
  整数除法换算，校准时先把
  `voltage_mv` 置 0 再调
  `adc_cali_raw_to_voltage`；`voltage_to_temp_c`
  的 `v` 以 `3300` 归一化，越界返回
  −999；采样间隔用
  `CONFIG_ADC_NTC_INTERVAL_MS`。

### 配置与循环语义与边界

- `app_main` 先 `adc_oneshot_new_unit`
  （`unit_id` 为 `ADC_UNIT`），再
  `adc_oneshot_config_channel` 以
  `ADC_ATTEN_DB_12` 与
  `ADC_BITWIDTH_DEFAULT` 配置
  `ADC_CHANNEL`；两步均用
  `ESP_ERROR_CHECK`。`cali_handle`
  初值 `NULL`，`calibrated` 由
  `calibration_init` 返回。
- `calibration_init` 的曲线拟合
  配置带 `chan`，直线拟合配置
  不带 `chan`；两者的 `atten` 均为
  `ADC_ATTEN_DB_12`、`bitwidth` 均为
  `ADC_BITWIDTH_DEFAULT`。`*out_handle`
  在 `calibrated` 为真或假时都
  写入 `handle`；未校准时打印
  `eFuse not burnt, skip software calibration`。
- 主循环 `raw` 初值 0，`adc_oneshot_read`
  失败用 `ESP_ERROR_CHECK` 中止；
  未校准时 `(raw * 3300) / ((1 << 12) - 1)`
  为整数除法，校准时先把
  `voltage_mv` 置 0 再调
  `adc_cali_raw_to_voltage`。`vTaskDelay`
  在打印后执行，实际周期包含
  一次读数耗时。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| NTC 10 kΩ 一端 | 3.3 V | — |
| NTC 其它端 | GPIO 2 | `CONFIG_ADC_NTC_GPIO` |
| 固定电阻 10 kΩ | GPIO 2 与 GND | — |

衰减默认 12 dB（`CONFIG_ADC_NTC_ATTEN_DB`，等同原 11 dB
设置），采样周期默认 1000 ms。

### 接线要点

- 分压节点接 GPIO 2（ADC1 通道 1）；
  NTC 一端接 3.3 V，固定电阻接 GND。
- 衰减固定为 12 dB（`ADC_ATTEN_DB_12`）；
  `CONFIG_ADC_NTC_ATTEN_DB` 只作记录。

## 预期行为

烧录后串口每秒打印一次，例如：

```text
I (xxx) adc_ntc: GPIO 2: raw 2048, 1650 mV, temp 25.0 C
```

### 预期输出示例

```text
Reading GPIO 2 (ADC1 channel 1, 11 dB) every 1000 ms
GPIO 2: raw 2048, 1650 mV, temp 25.0 C
GPIO 2: raw 1800, 1450 mV, temp 28.4 C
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

### 验证要点

- 每秒打印一次；加热或冷却 NTC 时
  温度随之变化。
- 电压越界时温度记 −999；先查分压。

## 状态

构建 VERIFIED（Round 8）。硬件读数未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
