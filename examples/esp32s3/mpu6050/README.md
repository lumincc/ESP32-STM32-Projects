# mpu6050 — ESP32-S3

## 目的

演示单颗 MPU6050 六轴传感器经 I2C 读取，并以互补滤波输出 Roll/Pitch。

## 原理

使用 ESP-IDF I2C master API 以 400 kHz 访问 MPU6050：先读
WHO_AM_I（0x75，应为 0x68）验证器件，写电源管理、采样率、
加速度与陀螺量程寄存器（±2 g、±250 deg/s）。启动时取
200 个陀螺样本求零偏均值并扣除。之后以 100 Hz 读 0x3B
起的 14 字节（加速度、温度、陀螺），用 `atan2f` 从加速度
算静态角度，再用互补滤波（alpha=0.98）融合陀螺积分；
每 500 ms 打印 Roll/Pitch 与温度。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_MPU6050_I2C_FREQUENCY_HZ` | 400000 | 范围 10000–400000；读失败先降到 100 kHz |
| `CONFIG_MPU6050_I2C_ADDR` | 104 (0x68) | AD0 高为 0x69（105）；范围 96–112 |
| `CONFIG_MPU6050_SAMPLE_HZ` | 100 | 滤波更新率；范围 10–200；`dt = 1 / SAMPLE_HZ` |
| `CONFIG_MPU6050_CALIB_SAMPLES` | 200 | 陀螺零偏均值样本数；范围 10–1000 |
| 超时 | 1000 ms | `reg_read`/`reg_write` 超时 |
| 标度 | 加速度 16384 / g，陀螺 131 / deg/s | ±2 g、±250 deg/s 量程 |
| 互补滤波 | alpha = 0.98 | 陀螺积分权重 0.98，加速度静态角度权重 0.02 |

### 寄存器表

| 寄存器 | 用途 |
| --- | --- |
| 0x75 | WHO_AM_I（期望 0x68） |
| 0x6B | 电源管理（写 0，唤醒） |
| 0x1A | 配置（写 0x03） |
| 0x1C | 加速度量程（写 0，±2 g） |
| 0x1B | 陀螺量程（写 0，±250 deg/s） |
| 0x3B | 数据区：14 字节，加速度 0–5、温度 6–7、陀螺 8–13 |

标定每 10 ms 读一次；主循环以 `1000 / SAMPLE_HZ` ms
间隔读一次。温度 = `be16(raw+6) / 340.0 + 36.5`。

### 故障排查

- WHO_AM_I 不是 0x68：先查地址 0x68/0x69 与
  SDA/SCL 接线；400 kHz 读失败时先降到
  100 kHz。
- 静止 Roll/Pitch 不接近 0：确认标定在
  静止状态完成；样本数不足或板子晃动
  时零偏估计不准。
- 读失败打印 `MPU6050 read failed`：先查
  I2C 时钟与接线，再查量程寄存器。
- 角度漂移：互补滤波 alpha=0.98，陀螺
  零偏残余会缓慢漂移；标定样本数越大
  零偏估计越稳。

### 滤波语义与边界

- 标定只取陀螺原始值（`raw[8]`/`raw[10]`/
  `raw[12]`）求均值整数零偏，不扣除加速度
  偏置；每样本间隔固定 10 ms（不是
  `1000 / SAMPLE_HZ`），且标定读失败直接
  `ESP_ERROR_CHECK` 中止，无重试。
- `dt = 1.0f / SAMPLE_HZ` 与 `delay_ms =
  1000 / SAMPLE_HZ` 是整数除法；`SAMPLE_HZ`
  设为 100 时 `delay_ms` 为 10 ms，与 `dt`
  的浮点近似一致；设为非整除值时延迟会
  截断，实际更新率略低于配置值。
- 主循环读失败只打印 `MPU6050 read failed`
  并跳过本轮，`roll`/`pitch` 不更新；打印
  用 `elapsed_ms` 累加 `delay_ms`，不以
  实际耗时为准；陀螺只用 X/Y 分量参与
  Roll/Pitch，Z 分量零偏只在标定中求均值。
  `complementary_angle` 用 `alpha * (prev +
  gyro_rate * dt) + (1 - alpha) * acc_angle`，
  静态角度用 `atan2f(ay, az)` 与
  `atan2f(-ax, az)`。

### 启动与寄存器语义与边界

- 启动顺序为先读 WHO_AM_I，再依次写
  `REG_PWR_MGMT_1` 0、`REG_CONFIG` 0x03、
  `REG_ACCEL_CONFIG` 0、`REG_GYRO_CONFIG`
  0，写后 `vTaskDelay` 50 ms；每一步均用
  `ESP_ERROR_CHECK`，失败直接中止。
- `be16` 以 `p[0] << 8 | p[1]` 组装大端
  有符号值；`REG_GYRO_XOUT_H`（0x43）与
  `REG_TEMP_H`（0x4B）常量只定义，不
  单独读取——数据区 0x3B 的 14 字节
  已包含温度与陀螺。
- `gyro_offset` 用 `int32_t` 累加后除以
  `CONFIG_MPU6050_CALIB_SAMPLES`（整数
  除法，截断）；`print_ms` 固定 500，
  `elapsed_ms` 为 `static int`，在主循环
  内累加 `delay_ms` 后复位。

### 总线与换算语义与边界

- `app_main` 先建 I2C 总线（`I2C_NUM_0`，
  `glitch_ignore_cnt` 7、内部上拉），再
  以 7 位地址添加设备；两步均用
  `ESP_ERROR_CHECK`。`reg_read` 先发
  1 字节寄存器地址再读 `len` 字节；
  `reg_write` 发 2 字节；超时均为
  `TIMEOUT_MS`（1000 ms）除以
  `portTICK_PERIOD_MS`。
- WHO_AM_I 只打印期望值 0x68，不做
  比对；不符时仍写寄存器并标定。
  标定循环 `raw[14]` 未初始化读后
  直接组装，`gyro_offset` 以
  `int32_t` 累加后除以样本数。
- 主循环 `ax`/`ay`/`az` 以
  `ACCEL_SCALE` 16384.0f 换算，
  `gx`/`gy` 以 `GYRO_SCALE` 131.0f
  换算并扣除零偏；温度以
  `be16(raw + 6) / 340.0f + 36.5f`
  换算。`roll`/`pitch` 初值 0，
  打印条件在累加 `delay_ms` 之前
  判断 `elapsed_ms >= print_ms`。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| MPU6050 VCC | 3.3 V | — |
| MPU6050 GND | GND | — |
| I2C SDA | GPIO 8 | `CONFIG_MPU6050_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_MPU6050_SCL_GPIO` |
| I2C 地址 | 0x68 | `CONFIG_MPU6050_I2C_ADDR`（AD0 高为 0x69） |

标定参数（采样率、标定样本数）可用 Kconfig 修改。

### 引脚冲突提示

默认 SDA/SCL 为 GPIO 8/9；若板上已有 I2C
占用这些引脚，改 `CONFIG_MPU6050_*_GPIO` 后
重新构建。总线内部上拉已启用。

## 预期行为

烧录后串口打印 `WHO_AM_I=0x68`、陀螺零偏，然后每 500 ms
打印一次，例如：

```text
I (xxx) mpu6050: roll 0.3 pitch -0.2 temp 24.5 C (ax 0.01 ay 0.02 az 1.00)
```

静止时 Roll/Pitch 应接近 0。

### 预期输出示例

```text
WHO_AM_I=0x68 (expect 0x68), addr 0x68
Calibrating gyro, 200 samples at 100 Hz...
Gyro offsets: X 12, Y -8, Z 3
roll 0.3 pitch -0.2 temp 24.5 C (ax 0.01 ay 0.02 az 1.00)
```

## 构建

```bash
cd examples/esp32s3/mpu6050
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认 WHO_AM_I、标定零偏与静止 Roll/Pitch 输出；倾斜
板子时角度随之变化。

### 验证要点

- 启动行确认 WHO_AM_I 与地址；标定
  后打印零偏均值。
- 静止 Roll/Pitch 接近 0；倾斜时角度
  随之变化；温度随环境变化。

## 状态

构建 VERIFIED（Round 6）。硬件读数未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
