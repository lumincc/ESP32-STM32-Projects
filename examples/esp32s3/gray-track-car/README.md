# gray-track-car — ESP32-S3

## 目的

演示五路灰度循迹小车：LM339 比较器输出驱动
六状态循迹逻辑，L298P 双电机执行转向。

## 原理

五路灰度传感器以 LM339 比较器把光敏电压与
电位器阈值比较，黑线输出低电平（`LOW = on line`）。
主循环以 `CONFIG_TRACK_POLL_MS`（默认 50 ms）
读 D1–D5，`decide` 按左（D1+D2）、中（D3）、
右（D4+D5）计数映射六状态：STOP（全无线）、
FORWARD（中线）、LEFT / RIGHT（单侧）、
LEFT_HARD / RIGHT_HARD（双侧）。`drive` 用
LEDC 13 位 PWM（`CONFIG_MOTOR_PWM_HZ` 默认
1000 Hz）驱动 ENA/ENB，并固定 IN1/IN3 高、
IN2/IN4 低为前进方向；占空比表为
FORWARD 4096/4096、LEFT 2048/4096、
RIGHT 4096/2048、硬转向 1024/4096 与
4096/1024。独立实现重写，参考 MIT 的
`YONG-UNO/EspCar`（`gray_sensor`、`motor_l298p`、
`track_fsm`）结构；HC-SR04 可选测距未实现，
无编码器闭环。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_TRACK_POLL_MS` | 50 | 传感器轮询间隔；范围 10–200 |
| `CONFIG_MOTOR_PWM_HZ` | 1000 | LEDC 13 位 PWM 频率；范围 100–20000 |
| LEDC | timer 0/1, channel 0/1 | ENA/ENB 各用一个 timer 与 channel |
| 占空比表 | 见下 | 13 位 PWM，最大值 8192 |
| 方向 | IN1/IN3 高，IN2/IN4 低 | 固定前进方向；反向需互换 IN 对 |

### 状态与占空比表

| 状态 | 条件 | 占空比 (ENA, ENB) |
| --- | --- | --- |
| STOP | 全无线 | 0, 0 |
| FORWARD | 中线 D3 压线 | 4096, 4096 |
| LEFT | 左侧单压 | 2048, 4096 |
| RIGHT | 右侧单压 | 4096, 2048 |
| LEFT_HARD | 左侧双压 (D1+D2) | 1024, 4096 |
| RIGHT_HARD | 右侧双压 (D4+D5) | 4096, 1024 |

`decide` 优先级：全无线 → STOP；中线 → FORWARD；
双侧 → 硬转向；单侧 → 软转向。只在状态变化时
调用 `drive` 并打印 `State ...: on_line ...`。

### 故障排查

- 状态恒为 STOP：阈值未调好或传感器未对准
  黑线；先在白纸与黑胶带上调电位器。
- 转向方向反了：互换 IN1/IN2 或 IN3/IN4
  电平（或改接线），无须改状态表。
- 电机不动：检查 ENA/ENB PWM 与电机电源
  共地；PWM 频率默认 1000 Hz。
- 5 V 输出风险：灰度输出为 5 V 开集电极上拉；
  若 GPIO 承受 5 V 有风险，加分压或用
  模块 3.3 V 输出选项。

### 状态语义与边界

- `decide` 优先级：全无线 → STOP；
  中线 → FORWARD；双侧 → 硬转向；
  单侧 → 软转向；中线优先于单侧。
- 只在状态变化时调用 `drive` 并打印；
  静止时不重复打印、不重复写 PWM。
- `drive` 固定 IN1/IN3 高、IN2/IN4
  低（前进方向）；硬转向只改占空比，
  不改方向电平。
- 输入均上拉；`LOW = on line`，电平
  读数直接映射为压线状态。

### 驱动与初始化语义与边界

- `drive` 每次先固定 IN1/IN3 高、IN2/IN4
  低（前进方向），再以 `duty_table` 写
  `LEDC_CHANNEL_0` 与 `LEDC_CHANNEL_1`；
  `set_motor` 每次先 `ledc_set_duty` 再
  `ledc_update_duty`。`LEDC_MAX_DUTY` 宏
  为 `1 << 13`（8192），未参与限幅；
  占空比表最大为 4096。
- `ledc_init` 用 `LEDC_TIMER_13_BIT` 与
  `LEDC_AUTO_CLK`，`intr_type` 为
  `LEDC_INTR_DISABLE`，`hpoint` 为 0；
  两个 timer（0/1）与 channel（0/1）分开。
- 主循环 `prev` 初值 `STATE_STOP`，首轮
  `decide` 结果若为 `STATE_STOP` 不调用
  `drive`；传感器初始化为输入加
  `GPIO_PULLUP_ONLY`，IN1–IN4 为输出。
  轮询间隔用 `CONFIG_TRACK_POLL_MS`，
  打印只在状态变化时发生。

### 计数与轮询语义与边界

- `decide` 把 `bool on_line[5]` 以整数
  求和：`left` 为 D1+D2，`mid` 为 D3，
  `right` 为 D4+D5；`left == 2` 与
  `right == 2` 判硬转向，`left`/`right`
  为 1 判软转向。`mid` 为真时
  直接返回 FORWARD，不看两侧计数；
  末尾 `return STATE_STOP` 是防御
  兜底，前面的分支已覆盖全部情形。
- 每轮 `on_line[i] = gpio_get_level(...) == 0`
  直接取电平，无消抖或滤波；
  `vTaskDelay` 在读与判断后执行，
  实际轮询周期包含读 GPIO 的耗时。
- `app_main` 先初始化 5 路传感器输入
  与 4 个 IN 输出，再以 timer 0/
  channel 0 配 ENA、timer 1/channel 1
  配 ENB；`ledc_channel_config` 的
  初始 `duty` 为 0。`drive` 用枚举
  顺序（`STATE_STOP` 为 0 …）索引
  `duty_table`；`set_motor` 的两次
  调用均用 `ESP_ERROR_CHECK`。

### 配置与状态语义与边界

- `LEDC_MODE` 固定为
  `LEDC_LOW_SPEED_MODE`；`ledc_init`
  的 `timer_cfg` 不设 `clk_cfg` 以外
  字段，`chan_cfg` 的 `duty` 初值 0、
  `hpoint` 为 0。`set_motor` 先
  `ledc_set_duty` 再 `ledc_update_duty`，
  两次均用 `ESP_ERROR_CHECK`。
- `state_name` 的 `default` 返回
  `?`；`drive` 的 `duty_table` 以
  枚举顺序索引，最大占空比 4096，
  `LEDC_MAX_DUTY`（`1 << 13`）不参与
  限幅。`decide` 的 `left`/`right`
  以 `int` 求和，`mid` 为 `int`。
- 主循环 `sensors[5]` 与 `ins[4]`
  以 `CONFIG_*` 宏初始化；传感器
  先设方向再设 `GPIO_PULLUP_ONLY`，
  IN1–IN4 只设输出方向。`prev`
  初值 `STATE_STOP`；`state != prev`
  时才 `drive` 并打印。

## 接线
| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| 灰度 D1 | GPIO 13 | `CONFIG_GRAY_D1_GPIO` |
| 灰度 D2 | GPIO 14 | `CONFIG_GRAY_D2_GPIO` |
| 灰度 D3 | GPIO 15 | `CONFIG_GRAY_D3_GPIO` |
| 灰度 D4 | GPIO 16 | `CONFIG_GRAY_D4_GPIO` |
| 灰度 D5 | GPIO 17 | `CONFIG_GRAY_D5_GPIO` |
| 灰度 VCC | 5 V | — |
| 灰度 GND | GND | — |
| L298P ENA | GPIO 18 | `CONFIG_MOTOR_ENA_GPIO` |
| L298P IN1 | GPIO 19 | `CONFIG_MOTOR_IN1_GPIO` |
| L298P IN2 | GPIO 20 | `CONFIG_MOTOR_IN2_GPIO` |
| L298P ENB | GPIO 21 | `CONFIG_MOTOR_ENB_GPIO` |
| L298P IN3 | GPIO 8 | `CONFIG_MOTOR_IN3_GPIO` |
| L298P IN4 | GPIO 9 | `CONFIG_MOTOR_IN4_GPIO` |
| 电机电源 | 6–12 V 独立 | — |

灰度输出为 5 V 开集电极上拉；若 GPIO
承受 5 V 有风险，加分压或用模块 3.3 V
输出选项。电机电源与逻辑电源共地。

### 接线要点

- 五路输入均配置上拉；黑线输出低电平
  （`LOW = on line`）。
- L298P 的 ENA/ENB 为 PWM 占空比输入；
  IN1–IN4 为方向输入，固定前进方向。

## 预期行为

烧录后小车在黑线中央时前进，偏左时左转、
偏右时右转，双侧压线时硬转；无信号时
STOP。串口在状态变化时打印
`State FORWARD: on_line ...`。阈值须先
在白纸与黑胶带上调电位器：白纸 LED 全灭、
黑胶带 LED 全亮，取中间值。

### 预期输出示例

```text
Gray track car: D1..D5 GPIO 13 14 15 16 17, ENA GPIO 18, IN1 GPIO 19, IN2 GPIO 20, ENB GPIO 21, IN3 GPIO 8, IN4 GPIO 9, PWM 1000 Hz. LOW = on line
State FORWARD: on_line 00100
State LEFT: on_line 10000
```

## 构建

```bash
cd examples/esp32s3/gray-track-car
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：把传感器对准白纸与黑线，确认
串口状态与转向方向；若方向反了，
互换 IN1/IN2 或 IN3/IN4 电平即可。

### 验证要点

- 白纸全灭、黑胶带全亮时取中间阈值；
  传感器对准黑线时 `on_line` 模式应
  对应状态表。
- 状态变化时串口打印；静止时不重复打印。
- HC-SR04 可选测距与编码器闭环未实现。

## 状态

构建 VERIFIED（Round 15）。硬件未烧录验证，记
INCONCLUSIVE；五路灰度、L298P 与电机可用性
未确认，HC-SR04 未实现，未运行的验证
明说未运行。
