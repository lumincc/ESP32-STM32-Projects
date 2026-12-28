# pwm — ESP32-S3

## 目的

演示用 LEDC PWM 让 LED 呼吸。

## 原理

使用 `driver/ledc.h` 的 LEDC 驱动。`app_main` 先用
`ledc_timer_config` 配置定时器 0(低速模式、13 位占空比、
4000 Hz),再用 `ledc_channel_config` 把通道 0 绑定到 GPIO 13。
循环里用 `ledc_set_duty` 与 `ledc_update_duty` 在 0 到满量程
之间把占空比往上、往下递增递减,每次用 `ESP_LOGI` 记录。
关键参数:定时器 0、低速模式、通道 0、13 位占空比、4000 Hz、
引脚默认 GPIO 13。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_PWM_GPIO` | 13 | LEDC 输出引脚 |
| `CONFIG_PWM_FREQUENCY_HZ` | 4000 | LEDC 定时器频率；范围 100–20000 |
| 定时器 / 通道 | timer 0, channel 0 | 低速模式，`LEDC_AUTO_CLK` |
| 占空比分辨率 | 13 位 | 最大占空比 8192（`1 << 13`） |
| 步长 | 128 | 每 15 ms 一步；`duty >= 8192` 时钳为 8191 并反向 |

`ledc_set_duty` 后必须 `ledc_update_duty` 才生效；到上限
钳为 `LEDC_MAX_DUTY - 1`，到下限钳为 0。

### 故障排查

- LED 无呼吸：确认 `ledc_update_duty` 已调用；
  只 `ledc_set_duty` 时占空比不生效。
- 亮度突变：步长 128 与 15 ms 间隔决定
  呼吸节奏；频率改动不改变步长。
- 无日志：每步打印 `Duty %d/%d (%d%%)`。

### 占空比语义与边界

- 13 位分辨率：占空比取值 0–8192，
  上限钳为 8191（`LEDC_MAX_DUTY - 1`）；
  百分比按 `duty * 100 / 8192` 计算。
- `hpoint` 为 0：高电平在周期起点；
  LED 极性反接时亮度反向。
- 低速模式 timer 0 与 channel 0
  绑定；`intr_type` 为 `LEDC_INTR_DISABLE`。
- 15 ms 步进使完整呼吸周期约
  64 × 15 ms ≈ 1 秒。

## 接线

不需要外部器件。LED 接在 GPIO 13,另一端接 GND(或按板子的
LED 极性接电源)。需要外部器件时按板子 LED 的接法确认极性。

| 信号 | 默认 | 可配置项 |
| --- | --- | --- |
| LED 输出 | GPIO 13 | `CONFIG_PWM_GPIO` |
| PWM 频率 | 4000 Hz | `CONFIG_PWM_FREQUENCY_HZ` |

用 `idf.py menuconfig` 在 *PWM Configuration* 里改引脚或频率,
或直接编辑 `sdkconfig.defaults`。

### 接线要点

- 只用一个 GPIO 输出；LED 另一端接
  GND 或按板极性接电源。

## 预期行为

烧录后 LED 亮度缓慢由暗变亮再变暗,循环往复。串口每步打印
一行,例如:

```text
I (xxx) pwm: Duty 128/8192 (1%)
I (xxx) pwm: Duty 256/8192 (3%)
```

### 预期输出示例

```text
Breathing LED on GPIO 13, 4000 Hz, 13-bit duty
Duty 0/8192 (0%)
Duty 128/8192 (1%)
Duty 8191/8192 (99%)
```

## 构建

```bash
cd examples/esp32s3/pwm
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`,已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行:

```bash
idf.py flash monitor
```

验证:LED 亮度按呼吸节奏渐变;串口占空比日志从 0 递增到
满量程再递减。

### 验证要点

- 启动行确认引脚与频率；占空比
  从 0 递增到 8191 再递减。

## 状态

构建 VERIFIED(Round 3)。硬件呼吸灯未烧录验证,记
INCONCLUSIVE,未运行的验证明说未运行。
