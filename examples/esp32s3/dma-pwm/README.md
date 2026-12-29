# dma-pwm — ESP32-S3

## 目的

演示电位器经 DMA ADC 采样控制 LEDC PWM 输出。

## 原理

电位器滑杆接 GPIO 2（ADC1 通道 1）。`adc_continuous` 以
10000 Hz 采样并通过 DMA 存入缓冲，转换完成回调通知
主任务；任务解析一帧取平均，再映射到 13-bit LEDC
占空比（5 kHz，低速模式，通道 0）。引脚与 DMA 配置
已按 ESP32-S3 复核：ADC1 通道 1 对应 GPIO 2。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_DMA_PWM_FREQUENCY_HZ` | 5000 | LEDC 低速模式频率；范围 1000–10000 |
| `CONFIG_DMA_PWM_ADC_FREQ_HZ` | 10000 | DMA ADC 采样率；范围 1000–20000 |
| LEDC | timer 0, channel 0, 13-bit | 最大占空比 8191 |
| ADC | `ADC_CONV_SINGLE_UNIT_1` | 12 位位宽，衰减 12 dB |
| 转换帧 | `READ_LEN` 256 | `max_store_buf_size` 1024 |
| 映射 | avg × 8191 / (2^12 − 1) | 超限钳为 8191 |

`conv_done_cb` 用 `vTaskNotifyGiveFromISR` 通知主任务；
主任务 `ulTaskNotifyTake` 后 `adc_continuous_read`
取一帧并 `adc_continuous_parse_data` 解析，只计
`valid` 的样本平均。

### 故障排查

- 占空比不动：确认电位器滑杆接 GPIO 2
  且两端接 3.3 V/GND；ADC 通道 1
  对应 GPIO 2。
- 读失败：主循环 `continue` 跳过该帧；
  先查 ADC 配置与采样率。
- 占空比跳变：DMA 缓冲帧平均后映射；
  采样率过高时帧平均更频繁。

### 转换与映射语义与边界

- `conv_done_cb` 以 `IRAM_ATTR` 从 ISR 用
  `vTaskNotifyGiveFromISR` 通知主任务；
  主任务 `ulTaskNotifyTake(pdTRUE,
  portMAX_DELAY)` 阻塞等待。`adc_continuous_read`
  以 `READ_LEN` 256 字节与超时 0 读取一帧，
  `ret != ESP_OK` 时 `continue` 跳过。
- `adc_continuous_parse_data` 的输出缓冲
  为 `READ_LEN / SOC_ADC_DIGI_RESULT_BYTES`
  个样本；只对 `valid` 样本求平均，
  `count == 0` 时 `continue`。占空比按
  `avg * 8191 / ((1 << SOC_ADC_DIGI_MAX_BITWIDTH)
  - 1)` 计算（12 位满量程 4095），超限
  钳为 8191；`ledc_set_duty` 后必须
  `ledc_update_duty` 才生效。
- 模式只取 `ADC_CHANNEL_1 & 0x7`、单位
  `ADC_UNIT_1`、衰减 `ADC_ATTEN_DB_12`、
  位宽 `SOC_ADC_DIGI_MAX_BITWIDTH`，单模式
  `pattern_num` 为 1。`max_store_buf_size`
  为 1024，`conv_frame_size` 为 256。

### 初始化与回调语义与边界

- 初始化顺序为先 `ledc_timer_config` 与
  `ledc_channel_config`，再 `adc_continuous_new_handle`
  与 `adc_continuous_config`，注册回调后
  `adc_continuous_start`；每一步均用
  `ESP_ERROR_CHECK`。
- `conv_done_cb` 以 `IRAM_ATTR` 从 ISR
  用 `vTaskNotifyGiveFromISR` 通知，
  返回 `must_yield == pdTRUE`；`task_handle`
  在 `adc_continuous_start` 后以
  `xTaskGetCurrentTaskHandle` 保存。
- 主循环 `ulTaskNotifyTake(pdTRUE,
  portMAX_DELAY)` 无超时等待；`adc_continuous_read`
  超时为 0，`ret != ESP_OK` 时 `continue`；
  `parsed` 缓冲为 `READ_LEN /
  SOC_ADC_DIGI_RESULT_BYTES` 个样本，
  `parse_data` 失败也 `continue`。

### 配置与采样语义与边界

- `timer_cfg` 的 `duty_resolution`
  为 `LEDC_DUTY_BITS`（13）、
  `timer_num` 为 `LEDC_TIMER`（0）、
  `freq_hz` 取 `CONFIG_DMA_PWM_FREQUENCY_HZ`；
  `chan_cfg` 的 `duty` 初值 0、
  `timer_sel` 为 `LEDC_TIMER`。
  `adc_cfg` 的 `max_store_buf_size`
  为 1024、`conv_frame_size` 为
  `READ_LEN`（256）。`dig_cfg` 的
  `sample_freq_hz` 取
  `CONFIG_DMA_PWM_ADC_FREQ_HZ`、
  `conv_mode` 为 `ADC_CONV_SINGLE_UNIT_1`。
- `pattern` 的 `channel` 以
  `ADC_CHANNEL_1 & 0x7` 掩码、
  `unit` 为 `ADC_UNIT_1`、
  `bit_width` 为 `SOC_ADC_DIGI_MAX_BITWIDTH`；
  `dig_cfg.pattern_num` 为 1，
  `adc_pattern` 指向 `pattern`。
  `cbs` 只设 `on_conv_done`，
  `adc_continuous_register_event_callbacks`
  的 `user_data` 为 `NULL`。
- 主循环 `result[READ_LEN]` 与
  `parsed` 数组未初始化；`ret_num`
  初值 0，`parsed_num` 初值 0。
  `avg` 以 `uint32_t` 除法求得，
  `duty` 以 `uint64_t` 中间计算
  后钳为 `LEDC_MAX_DUTY`（8191）。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| 电位器滑杆 | GPIO 2 | `CONFIG_DMA_PWM_ADC_GPIO` |
| 电位器一端 | 3.3 V | — |
| 电位器另一端 | GND | — |
| PWM 输出 | GPIO 13 | `CONFIG_DMA_PWM_GPIO` |

PWM 频率默认 5000 Hz，ADC 采样率默认 10000 Hz。

### 接线要点

- 电位器滑杆接 GPIO 2（ADC1 通道 1）；
  两端接 3.3 V 与 GND。
- PWM 输出为 GPIO 13；LEDC 低速模式
  timer 0 / channel 0。

## 预期行为

烧录后串口打印 ADC 平均值与 PWM 占空比；旋转电位器
时占空比随之变化，GPIO 13 输出 PWM 波形。

### 预期输出示例

```text
PWM GPIO 13 at 5000 Hz, 13-bit; DMA ADC GPIO 2 at 10000 Hz
ADC avg 2048 -> PWM duty 4095/8191
```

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

### 验证要点

- 启动行确认 PWM 与 ADC 引脚/频率。
- 旋转电位器时串口占空比随之
  变化；GPIO 13 波形同步。

## 状态

构建 VERIFIED（Round 8）。硬件波形未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
