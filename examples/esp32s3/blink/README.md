# blink — ESP32-S3

## 目的

演示在 ESP32-S3 上用 GPIO 驱动 LED 闪烁。

## 原理

使用 `driver/gpio.h` 的 GPIO 驱动。`app_main` 把配置引脚设为
输出 (`gpio_set_direction(GPIO_MODE_OUTPUT)`),然后在循环里用
`gpio_set_level` 在 0 与 1 之间切换,每次切换用
`vTaskDelay(CONFIG_BLINK_PERIOD_MS / portTICK_PERIOD_MS)` 等待
一个周期,并用 `ESP_LOGI` 记录状态。关键参数:引脚默认 GPIO 13,
切换周期默认 500 ms。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_BLINK_GPIO` | 13 | 输出引脚；范围 `ENV_GPIO_RANGE_MIN`–`ENV_GPIO_OUT_RANGE_MAX`；避免闪存/串口占用引脚 |
| `CONFIG_BLINK_PERIOD_MS` | 500 | 切换间隔；范围 10–3600000 |
| 电平 | 0/1 交替 | `level = !level`；启动先 `gpio_reset_pin` |

每周期先写电平再打印，再等待周期；`vTaskDelay` 用
`CONFIG_BLINK_PERIOD_MS / portTICK_PERIOD_MS` 换算。

### 故障排查

- LED 不亮：确认引脚为输出且 LED 极性与
  GND 接法对应；`gpio_reset_pin` 后再
  `gpio_set_direction`。
- 闪烁频率不对：周期以 ms 计，改
  `CONFIG_BLINK_PERIOD_MS` 后重新构建。
- 无串口日志：`ESP_LOGI` 每周期打印
  `GPIO %d -> ON/OFF (level %d)`。

### 时序与边界

- 先写电平、后打印、再等待：日志
  时间戳比实际切换晚一个周期。
- `vTaskDelay` 以 `portTICK_PERIOD_MS`
  换算；周期小于一个 tick 时
  实际间隔被向上取整。
- `gpio_reset_pin` 清除旧配置；
  输出方向只设一次，循环只写电平。
- 周期范围 10–3600000 ms；极小
  周期时串口日志可能淹没切换。

## 接线

不需要外部器件。LED 接在 GPIO 13,另一端接 GND(或按板子的
LED 极性接电源)。需要外部器件时按板子 LED 的接法确认极性。

| 信号 | 默认 | 可配置项 |
| --- | --- | --- |
| LED GPIO | GPIO 13 | `CONFIG_BLINK_GPIO` |
| 切换周期 | 500 ms | `CONFIG_BLINK_PERIOD_MS` |

用 `idf.py menuconfig` 在 *Blink Configuration* 里改引脚或周期,
或直接编辑 `sdkconfig.defaults`。

### 接线要点

- 只用一个 GPIO 输出；LED 另一端接
  GND 或按板极性接电源。

## 预期行为

烧录后 LED 每 500 ms 在亮与灭之间切换。串口日志每周期一行,
例如:

```text
I (xxx) blink: GPIO 13 -> ON (level 1)
I (xxx) blink: GPIO 13 -> OFF (level 0)
```

### 预期输出示例

```text
Configuring GPIO 13, period 500 ms
GPIO 13 -> ON (level 1)
GPIO 13 -> OFF (level 0)
```

## 构建

```bash
cd examples/esp32s3/blink
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`,已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行:

```bash
idf.py flash monitor
```

验证:LED 按 500 ms 周期闪烁;串口每 500 ms 打印一行 ON/OFF
日志,与 `ESP_LOGI` 输出对应。

### 验证要点

- 启动行确认引脚与周期；每周期
  一行 ON/OFF 日志。

## 状态

构建 VERIFIED(Round 1)。硬件闪烁未烧录验证,记 INCONCLUSIVE,
未运行的验证明说未运行。
