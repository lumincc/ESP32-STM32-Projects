# motor-monitor — ESP32-S3

## 目的

监测直流电机的振动健康：用 ADXL345 三轴加速度计采样振动，用 FFT
提取一次转频（1x）分量，用光电转速传感器测 RPM，超过健康基线时
标记不平衡。

## 原理

### ADXL345 SPI 与寄存器

ADXL345 用 SPI 模式 3（CPOL=1，CPHA=1）访问，MSB 先行。首字节为
命令：读为 `0x80 | reg`，写为 `reg`，随后传输数据字节；多字节读
自动递增寄存器地址。启动时读 DEVID 并打印（非 0xE5 时警告），
然后写 DATA_FORMAT、BW_RATE 与 POWER_CTL：

| 寄存器 | 用途 |
| --- | --- |
| 0x00 | DEVID，期望 0xE5 |
| 0x1E | DATA_FORMAT：bit 3 自测试、bit 2 四线 SPI 选择、bits 1:0 量程 |
| 0x1F | BW_RATE：bits 3:0 输出数据率码，0x0C 为 400 Hz |
| 0x20 | POWER_CTL：bit 3 量测模式、bit 0 掉电 |
| 0x32–0x37 | DATAX/Y/Z 数据，低字节在前、高字节在后 |

DATA_FORMAT 写 `0x08 | range_code`（四线 SPI、无自测试）；
BW_RATE 写 0x0C（400 Hz）；POWER_CTL 写 0x08（量测模式）。
量程码 `CONFIG_MOTOR_ADXL_RANGE` 映射为 0=+/-2g、1=+/-4g、
2=+/-8g、3=+/-16g。

每个轴的 10 位有符号计数为
`raw = (int16_t)((high << 8) | low) >> 6`，换算为
`g = raw * (range_g / 512.0f)`，其中 `range_g` 为 2、4、8 或 16。
采样任务按固定 2.5 ms 节拍（`esp_timer` 截止时间）读 6 个数据
字节；FreeRTOS tick 为 100 Hz，过粗无法表达 2.5 ms，因此节拍用
`esp_timer` 忙等。每窗采 `MOTOR_FFT_SIZE` 个样本（默认 256，
即 0.64 s），存入 `vibration_sample_t`（原始计数与三轴 g 值）。

### FFT 与 1x 提取

FFT 为自带的迭代 radix-2 Cooley–Tukey，作用在 float 实部/虚部
数组上（位反转输入、逐级旋转因子）。每轴先减均值，再乘 Hann 窗
做 FFT；频点 `bin` 的幅值换算为 g：
`amplitude = 4 * |X[bin]| / N`（4/N 为 Hann 相干增益 0.5 的
校正）。1x 频点由当前 RPM 求得：
`bin = round((rpm / 60) * (N / 400))`，钳制到 N/2；rpm 为 0 或
bin 为 0 时 1x 记为 0。三个轴在同一 bin 的幅值合成矢量：
`one_x_g = sqrt(ax^2 + ay^2 + az^2)`。FFT 大小必须为 2 的幂，
非 2 的幂配置在运行时回退到 256 并打印警告。

### RPM 与基线判定

TCRT5000 输出接 GPIO 下降沿中断，中断处理函数递增 volatile
脉冲计数。转速任务每 1 s 用 `esp_timer` 量实际窗口时长，在
`tach_mutex` 下取走并清零计数，计算
`rpm = pulses * 60 / (window_seconds * blades_per_rev)`，再在
`rpm_mutex` 下发布给分析任务读取。基线
`MOTOR_BASELINE_G` 以毫 g 配置（默认 100，即 0.100 g），
`imbalance = one_x_g > baseline_g`，`ratio = one_x_g / baseline_g`，
结果存入 `health_report_t` 并逐窗打印。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| ADXL345 VCC | 3.3 V | — |
| ADXL345 GND | GND | — |
| SPI SCK | GPIO 12 | `CONFIG_MOTOR_ADXL_SCK_GPIO` |
| SPI MOSI | GPIO 11 | `CONFIG_MOTOR_ADXL_MOSI_GPIO` |
| SPI MISO | GPIO 13 | `CONFIG_MOTOR_ADXL_MISO_GPIO` |
| SPI CS | GPIO 10 | `CONFIG_MOTOR_ADXL_CS_GPIO` |
| TCRT5000 OUT | GPIO 47 | `CONFIG_MOTOR_TACH_GPIO` |
| TCRT5000 VCC / GND | 3.3 V / GND | — |

TCRT5000 输出为低电平有效，叶片遮挡时下降沿触发计数；输入配
上拉。转子叶片数由 `CONFIG_MOTOR_BLADES` 给定（默认 2）。
SPI 时钟默认 1000000 Hz，范围 100000–5000000 Hz。引脚默认
10–13 与 47，无厂商板绑定，改 `CONFIG_MOTOR_*` 后重新构建。

## 预期行为

烧录后串口先打印启动行，随后每窗打印一条健康行，例如：

```text
I (xxx) motor_monitor: ADXL345 DEVID 0xE5
I (xxx) motor_monitor: Motor monitor ready: SCK GPIO 12, MOSI 11, MISO 13, CS 10, 1000000 Hz, range 0, tach GPIO 47, blades 2, FFT 256 @ 400 Hz, baseline 0.100 g
I (xxx) motor_monitor: rpm=1500.0 1x=0.0234 g baseline=0.1000 g ratio=0.23 status=OK
```

健康行每窗（默认约 0.64 s 加处理时间）刷新一次，rpm 每秒由
转速任务更新。`status=IMBALANCE` 表示 1x 超过基线。电机停转时
rpm 应趋近 0，1x 应趋近 0。

## 构建

```bash
cd examples/esp32s3/motor-monitor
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

验证：确认 DEVID 为 0xE5、启动行引脚与基线；转动电机时 rpm
随转速变化，健康行持续刷新；1x 超过基线时 status 变为
`IMBALANCE`。可用 `tools/serial-echo-check.py` 检查回显。
硬件行为 INCONCLUSIVE，未烧录任何硬件，未运行硬件验证。

## 状态

构建 VERIFIED：`idf.py fullclean && idf.py build` 成功，
退出码 0，`warning:` 出现 0 次，`motor-monitor.bin` 大小
0x34530 字节（214320 字节）。硬件行为 INCONCLUSIVE，未烧录
任何硬件，未运行硬件验证。
