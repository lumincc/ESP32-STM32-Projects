# dma-pwm — ESP32-S3

## 目的

演示电位器经 DMA ADC 采样控制 LEDC PWM 输出。

## 原理

电位器滑杆接 GPIO 2（ADC1 通道 1）。`adc_continuous` 以
10000 Hz 采样并通过 DMA 存入缓冲，转换完成回调通知
主任务；任务解析一帧取平均，再映射到 13-bit LEDC
占空比（5 kHz，低速模式，通道 0）。引脚与 DMA 配置
已按 ESP32-S3 复核：ADC1 通道 1 对应 GPIO 2。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| 电位器滑杆 | GPIO 2 | `CONFIG_DMA_PWM_ADC_GPIO` |
| 电位器一端 | 3.3 V | — |
| 电位器另一端 | GND | — |
| PWM 输出 | GPIO 13 | `CONFIG_DMA_PWM_GPIO` |

PWM 频率默认 5000 Hz，ADC 采样率默认 10000 Hz。

## 预期行为

烧录后串口打印 ADC 平均值与 PWM 占空比；旋转电位器
时占空比随之变化，GPIO 13 输出 PWM 波形。

## 构建

```bash
cd examples/esp32s3/dma-pwm
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：旋转电位器时确认串口占空比变化与 GPIO 13
波形同步。

## 状态

构建 VERIFIED（Round 8）。硬件波形未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
