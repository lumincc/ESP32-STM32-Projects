# adc — ESP32-S3

## 目的

演示读取 ADC 电压并在串口打印电压值。

## 原理

使用 `esp_adc/adc_oneshot.h` 的 ADC 单次采样驱动和
`esp_adc/adc_cali.h` 的校准。`app_main` 创建 ADC1 单位,
以 12 dB 衰减和默认位宽配置通道 0,然后用
`adc_oneshot_read` 读取原始值;若校准可用,再用
`adc_cali_raw_to_voltage` 转成毫伏并用 `ESP_LOGI` 打印。
关键参数:ADC1 通道 0(对应 GPIO 1)、12 dB 衰减、默认 1 秒
采样间隔。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_ADC_GPIO` | 1 | ADC1 通道 0（`ADC1_GPIO1_CHANNEL`）；代码只支持 GPIO 1 |
| `CONFIG_ADC_INTERVAL_MS` | 1000 | 范围 100–60000 |
| 衰减 | 12 dB | `ADC_ATTEN_DB_12`，`ADC_BITWIDTH_DEFAULT` |
| 校准 | 曲线拟合 → 直线拟合 | 两者都失败时打印 `eFuse not burnt` |

`calibration_init` 先试曲线拟合，失败再试直线拟合；
都失败时只打印原始值（`uncalibrated`）。改
`CONFIG_ADC_GPIO` 为非 1 时编译报错——本实例只接
GPIO 1。

### 故障排查

- 无电压（只打印 raw）：eFuse 未烧录
  时跳过软件校准；先查校准日志。
- 数值不变：确认信号电压接 GPIO 1
  且信号地共地；改变输入电压时
  数值应随之变化。
- 编译报错：`CONFIG_ADC_GPIO` 只支持
  1；改其他引脚需改代码中的
  `ADC_UNIT`/`ADC_CHANNEL` 映射。

### 校准语义与边界

- 曲线拟合优先于直线拟合；两者都
  失败时只打印原始值，不估算电压。
- 衰减固定 12 dB 与默认位宽；
  `CONFIG_ADC_GPIO` 只作记录，
  实际通道由 `#define` 映射决定。
- 单次采样 `adc_oneshot_read`；无
  采样平均，单点噪声直接体现在
  读数上。
- 输入电压超出 12 dB 衰减的量程
  时读数饱和；先查信号电压范围。

## 接线

需要外部器件:一个电压源或传感器输出。

| 信号 | 默认 | 可配置项 |
| --- | --- | --- |
| ADC 输入 | GPIO 1 (ADC1 通道 0) | `CONFIG_ADC_GPIO` |
| 采样间隔 | 1000 ms | `CONFIG_ADC_INTERVAL_MS` |

信号电压接 GPIO 1,信号地共地。GPIO 1 是 ESP32-S3 上 ADC1
通道 0(`ADC1_GPIO1_CHANNEL`)。若 eFuse 校准数据未烧录,只打印
原始值。用 `idf.py menuconfig` 在 *ADC Configuration* 里改采样
间隔,或直接编辑 `sdkconfig.defaults`。本实例只接 GPIO 1。

### 接线要点

- 信号电压接 GPIO 1，信号地共地；
  只接 GPIO 1（ADC1 通道 0）。

## 预期行为

烧录后,每 1 秒打印一行,例如:

```text
I (xxx) adc: GPIO 1: raw 1234, 1650 mV
```

未校准时打印 `GPIO 1: raw 1234 (uncalibrated)`。

### 预期输出示例

```text
ADC calibration ready
Reading GPIO 1 (ADC1 channel 0) every 1000 ms
GPIO 1: raw 1234, 1650 mV
```

## 构建

```bash
cd examples/esp32s3/adc
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`,已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行:

```bash
idf.py flash monitor
```

验证:串口每秒打印一行原始值/电压;改变输入电压时数值随之
变化。

### 验证要点

- 每秒打印一次；校准可用时打印
  毫伏，未校准时打印 `uncalibrated`。
- 改变输入电压时数值随之变化。

## 状态

构建 VERIFIED(Round 3)。硬件电压读取未烧录验证,记
INCONCLUSIVE,未运行的验证明说未运行。
