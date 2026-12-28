# gpio-interrupt — ESP32-S3

## 目的

演示按键 GPIO 中断并在串口打印触发。

## 原理

使用 `driver/gpio.h` 的 GPIO 中断。`app_main` 把配置引脚设为
上拉输入并启用 `GPIO_INTR_ANYEDGE` 中断,然后
`gpio_install_isr_service` 安装中断服务并把 ISR 挂到该引脚。
ISR 只把引脚编号发到 FreeRTOS 队列;`gpio_task` 取出事件并用
`ESP_LOGI` 打印计数与电平。关键参数:引脚默认 GPIO 14,上拉
输入,双沿触发。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_GPIO_INTERRUPT_GPIO` | 14 | 输入引脚；上拉输入 |
| 中断类型 | `GPIO_INTR_ANYEDGE` | 下降沿（按下）与上升沿（松开）都触发 |
| 队列 | 10 个 `uint32_t` | ISR 只发引脚编号，任务打印电平 |
| 任务 | `gpio_interrupt_task`, 2048, 优先级 10 | `xQueueReceive` 等待 |

`gpio_isr_handler` 以 `IRAM_ATTR` 运行，`xQueueSendFromISR`
发事件后 `portYIELD_FROM_ISR`；`gpio_task` 按电平打印
`press (falling edge)` 或 `release (rising edge)`。

### 故障排查

- 无中断日志：确认按键一端接 GPIO 14、
  另一端接 GND；上拉输入时按下电
  平变低。
- 只触发一次：`ANYEDGE` 应双沿触发；
  检查 `gpio_install_isr_service(0)` 与
  `gpio_isr_handler_add` 是否成功。
- 计数不连续：队列深度 10，快速连按
  时可能丢事件；先慢按验证。

## 接线

需要外部器件:一个按键。

| 信号 | 默认 | 可配置项 |
| --- | --- | --- |
| 按键输入 | GPIO 14 | `CONFIG_GPIO_INTERRUPT_GPIO` |

按键一端接 GPIO 14,另一端接 GND。按下时电平变低(下降沿),
松开时电平变高(上升沿)。用 `idf.py menuconfig` 在
*GPIO Interrupt Configuration* 里改引脚,或直接编辑
`sdkconfig.defaults`。

### 接线要点

- 按键一端接 GPIO 14，另一端接 GND；
  上拉输入。

## 预期行为

烧录后,每次按下或松开按键,串口打印一行,例如:

```text
I (xxx) gpio_interrupt: Interrupt #1: GPIO 14 level 0 (press (falling edge))
I (xxx) gpio_interrupt: Interrupt #2: GPIO 14 level 1 (release (rising edge))
```

### 预期输出示例

```text
Listening on GPIO 14 (pull-up, any edge)
Interrupt #1: GPIO 14 level 0 (press (falling edge))
Interrupt #2: GPIO 14 level 1 (release (rising edge))
```

## 构建

```bash
cd examples/esp32s3/gpio-interrupt
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`,已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行:

```bash
idf.py flash monitor
```

验证:按下和松开按键,串口各打印一行中断日志,电平与方向对应。

### 验证要点

- 按下打印 `level 0 (press)`，松开
  打印 `level 1 (release)`。

## 状态

构建 VERIFIED(Round 3)。硬件按键触发未烧录验证,记
INCONCLUSIVE,未运行的验证明说未运行。
