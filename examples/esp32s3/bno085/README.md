# bno085 — ESP32-S3

## 目的

演示 BNO085 九轴 IMU 经 I2C 读取芯片 ID、页 ID 与
传感器 Hub 状态。

## 原理

BNO085 用 I2C 寄存器：0x00 芯片 ID（应为 0x0F），
0x07 页 ID，0x3E Sensor Hub。启动时复位 GPIO 2，
读芯片 ID 与页 ID，随后每 1 秒读 Sensor Hub 并打印
INT 引脚电平。ADS1115 前端与 3D 仪表为可选，
本实例不包含。

### 关键参数与调优

- 复位序列：RST 拉低 10 ms 后抬高，再等待
  100 ms；随后读芯片 ID，再写页 ID 0x00 并
  回读验证。
- `reg_read` 用 `i2c_master_transmit_receive`
  以寄存器地址读 1 字节；`reg_write` 以
  2 字节（寄存器 + 值）写。
- Sensor Hub（0x3E）只读 1 字节状态；本实例
  不解析 Sensor Hub 内部数据包、不配置
  传感器 Hub 报告模式。
- `CONFIG_BNO085_PRINT_INTERVAL_MS`（默认 1000）
  是状态打印周期，不是数据采样率；INT
  引脚只读电平，不做中断触发。
- 400 kHz I2C 下若读失败，先降到 100 kHz
  排除时序问题，再查地址（应为 0x4A）。

### 寄存器表

| 寄存器 | 用途 |
| --- | --- |
| 0x00 | 芯片 ID（期望 0x0F） |
| 0x07 | 页 ID（写 0x00 后回读） |
| 0x3E | Sensor Hub 状态（只读 1 字节） |

超时固定 1000 ms；I2C 频率默认 400000 Hz，
范围 10000–400000；地址 74 (0x4A)，范围 64–79。

### 故障排查

- 芯片 ID 不是 0x0F：先确认复位脉冲已执行，
  再查地址 0x4A 与 SDA/SCL 接线；400 kHz
  读失败时先降到 100 kHz。
- Sensor Hub 读失败：查 RST 时序是否被
  中断；本实例只读 0x3E 单字节，值异常
  时先确认页 ID 已写为 0x00。
- INT 电平恒定：INT 只读电平，本实例不
  配置 Sensor Hub 报告；恒定电平不代表
  器件失效。
- 无打印：查 `CONFIG_BNO085_PRINT_INTERVAL_MS`
  与 I2C 总线是否被其他器件占用。

### 读数语义与边界

- `reg_read`/`reg_write` 的超时统一为
  `TIMEOUT_MS / portTICK_PERIOD_MS`（1000 ms，
  即 100 个 tick）；启动阶段的芯片 ID、页 ID
  读/写用 `ESP_ERROR_CHECK`，失败直接中止，
  无重试；循环阶段只读 Sensor Hub 1 字节，
  成功打印、失败打印 `BNO085 read failed`。
- 总线启用内部上拉，`glitch_ignore_cnt` 为 7；
  INT 先设为输入，再执行复位脉冲。打印间隔
  是 `vTaskDelay`，不是采样率；Sensor Hub
  只读单字节状态，不解析内部数据包。

### 启动顺序语义与边界

- `app_main` 先 `i2c_new_master_bus` 与
  `i2c_master_bus_add_device`，再设 INT
  为输入、RST 为输出，执行复位脉冲
  （低 10 ms、抬高后等 100 ms），再读
  芯片 ID、写页 ID 0x00 并回读。
- 启动阶段的芯片 ID、页 ID 读/写均用
  `ESP_ERROR_CHECK`，失败直接中止；
  主循环只读 Sensor Hub 1 字节，成功
  打印、失败打印 `BNO085 read failed`。
- `reg_write` 以 2 字节（寄存器 + 值）
  写；`reg_read` 以 `i2c_master_transmit_receive`
  读；`TIMEOUT_MS` 为 1000 ms，
  `glitch_ignore_cnt` 为 7，内部上拉已
  启用。打印间隔用 `vTaskDelay`，
  不含实际读耗时。

### 配置与循环语义与边界

- `bus_config` 用 `I2C_NUM_0`、
  `I2C_CLK_SRC_DEFAULT`、
  `glitch_ignore_cnt` 7、内部上拉；
  `dev_config` 的 `dev_addr_length`
  为 `I2C_ADDR_BIT_LEN_7`，地址取
  `CONFIG_BNO085_I2C_ADDR`，时钟取
  `CONFIG_BNO085_I2C_FREQUENCY_HZ`。
  `dev_handle` 为静态全局变量，
  `reg_read`/`reg_write` 以其读写。
- `reg_write` 的 `buf[2]` 依次为
  寄存器与值；`reg_read` 以
  `i2c_master_transmit_receive` 先发
  1 字节寄存器地址再读 `len` 字节；
  超时均为 `TIMEOUT_MS`（1000 ms）
  除以 `portTICK_PERIOD_MS`。
- 主循环 `hub` 预置零值；读成功
  时打印 `Sensor hub` 与当前
  `gpio_get_level(CONFIG_BNO085_INT_GPIO)`，
  失败打印 `BNO085 read failed`。
  `vTaskDelay` 在成功与失败后都
  执行；`CONFIG_BNO085_PRINT_INTERVAL_MS`
  只决定间隔，不含读耗时。

### 配置与循环语义与边界

- `bus_config` 的 `i2c_port` 为
  `I2C_NUM_0`、`clk_source` 为
  `I2C_CLK_SRC_DEFAULT`、
  `glitch_ignore_cnt` 为 7、内部
  上拉已启用。`dev_config` 的
  `dev_addr_length` 为
  `I2C_ADDR_BIT_LEN_7`，`scl_speed_hz`
  取 `CONFIG_BNO085_I2C_FREQUENCY_HZ`。
- `reg_read` 的 `len` 为 1；
  `reg_write` 的 `buf[2]` 依次为
  寄存器与值。`chip_id`、`page`
  与 `hub` 均预置零值；读成功
  后打印期望值 0x0F 与页 ID。
- 主循环 `hub` 以 `uint8_t` 读；
  打印时 `gpio_get_level` 取
  `CONFIG_BNO085_INT_GPIO` 电平。
  `vTaskDelay` 用
  `CONFIG_BNO085_PRINT_INTERVAL_MS`，
  在成功与失败后都执行。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| BNO085 VCC | 3.3 V | — |
| BNO085 GND | GND | — |
| I2C SDA | GPIO 5 | `CONFIG_BNO085_SDA_GPIO` |
| I2C SCL | GPIO 6 | `CONFIG_BNO085_SCL_GPIO` |
| INT | GPIO 1 | `CONFIG_BNO085_INT_GPIO` |
| RST | GPIO 2 | `CONFIG_BNO085_RST_GPIO` |
| I2C 地址 | 0x4A | `CONFIG_BNO085_I2C_ADDR` |

I2C 频率默认 400000 Hz，打印间隔默认 1000 ms。
地址为 7 位 0x4A（十进制 74）；RST/INT
定义须与板上标注一致。

### 引脚冲突提示

默认 SDA/SCL 为 GPIO 5/6，INT/RST 为 GPIO 1/2；
若板上已有占用，改 `CONFIG_BNO085_*_GPIO` 后
重新构建。总线内部上拉已启用。

## 预期行为

烧录后串口打印 `BNO085 chip ID 0x0F`、页 ID，随后每
1 秒打印 Sensor Hub 与 INT 电平。

### 预期输出示例

```text
BNO085 chip ID 0x0F (expect 0x0F), addr 0x4A
Page ID 0x00
Sensor hub 0x00, INT level 0
Sensor hub 0x01, INT level 1
```

## 构建

```bash
cd examples/esp32s3/bno085
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认芯片 ID 为 0x0F、Sensor Hub 读数周期正常。

### 验证要点

- 启动行确认芯片 ID 0x0F 与页 ID 0x00。
- 每 1 秒打印 Sensor Hub 单字节与 INT
  电平；读失败打印 `BNO085 read failed`。
- Sensor Hub 数据包与报告模式未配置，
  属预期。

## 状态

构建 VERIFIED（Round 10；Round 14 仅深化文档）。
硬件读数未烧录验证，记 INCONCLUSIVE，
未运行的验证明说未运行。
