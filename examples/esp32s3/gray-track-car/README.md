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

## 预期行为

烧录后小车在黑线中央时前进，偏左时左转、
偏右时右转，双侧压线时硬转；无信号时
STOP。串口在状态变化时打印
`State FORWARD: on_line ...`。阈值须先
在白纸与黑胶带上调电位器：白纸 LED 全灭、
黑胶带 LED 全亮，取中间值。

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

## 状态

构建 VERIFIED（Round 15）。硬件未烧录验证，记
INCONCLUSIVE；五路灰度、L298P 与电机可用性
未确认，HC-SR04 未实现，未运行的验证
明说未运行。
