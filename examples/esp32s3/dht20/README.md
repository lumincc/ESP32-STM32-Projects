# dht20 — ESP32-S3

## 目的

演示 DHT20 温湿度传感器经 I2C 读取并周期打印。

## 原理

DHT20 是 I2C 传感器，7 位地址 0x68。`dht20_read` 先发送
触发字节 0x2C，等待 100 ms，再读 6 字节：前 2 字节为湿度
原始值，后 2 字节为温度原始值，最后 2 字节 CRC。换算：
湿度 = raw/65535*100，温度 = raw/65535*200-50。采样任务
每 2 秒读一次并打印结果。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_DHT20_I2C_ADDR` | 104 (0x68) | 7 位地址，范围 96–112 |
| `CONFIG_DHT20_I2C_FREQUENCY_HZ` | 100000 | 范围 10000–400000；读失败先降频排查 |
| `CONFIG_DHT20_SAMPLE_INTERVAL_MS` | 2000 | 范围 1000–60000 |
| 触发后等待 | 100 ms | 固定；传感器需完成测量 |
| 超时 | 1000 ms | I2C 读/写超时 |

### 寄存器与数据格式

| 字节 | 用途 |
| --- | --- |
| 触发字节 0x2C | 发送后等待 100 ms 再读 |
| data[0..1] | 湿度原始值（大端） |
| data[2..3] | 温度原始值（大端） |
| data[4..5] | CRC（本实例不校验） |

换算：湿度 = raw/65535 × 100；温度 =
raw/65535 × 200 − 50。CRC 未校验，读到
的数值不保证完整性。

### 故障排查

- 读失败打印 `DHT20 read failed`：先查
  I2C 时钟与地址；确认 SDA/SCL 接线
  与上拉。
- 数值恒定或异常：确认触发后等待 100 ms
  已执行；采样间隔不小于 1000 ms。
- 数值与环境不符：CRC 未校验；触发读
  失败时数值不可信。

### 采样语义与边界

- 触发字节 0x2C 后固定等待 100 ms
  再读 6 字节；等待不足时读到
  未就绪数据。
- data[4..5] CRC 未校验；读到数
  值不保证完整性。
- 湿度与温度按大端 16 位换算；
  湿度范围 0–100，温度范围
  −50–150（公式边界）。
- 采样间隔默认 2000 ms；低于 1000 ms
  时 Kconfig 不允许。

### 读数语义与边界

- `dht20_read` 先发送 1 字节触发 0x2C，
  `vTaskDelay` 100 ms 后以
  `i2c_master_transmit_receive` 的
  `NULL` 指针与长度 0 只读 6 字节；
  任一步失败直接返回 `ret`，不重试。
- `h_raw`/`t_raw` 按大端拼接
  （`data[0] << 8 | data[1]` 与
  `data[2] << 8 | data[3]`）；`data[4..5]`
  直接丢弃，不校验 CRC。湿度公式
  `raw / 65535.0f * 100.0f`、温度公式
  `raw / 65535.0f * 200.0f - 50.0f`，
  无范围钳制。
- `sample_task` 只在 `ESP_OK` 时打印
  数值，失败只打印 `DHT20 read failed`；
  采样间隔用 `CONFIG_DHT20_SAMPLE_INTERVAL_MS`。

### 启动与任务语义与边界

- `app_main` 以 `I2C_NUM_0` 建总线
  （`glitch_ignore_cnt` 7、内部上拉），
  再以 7 位地址添加设备；两步均用
  `ESP_ERROR_CHECK`。随后打印就绪行
  并创建 `sample_task`（栈 4096、
  优先级 5）；初始化不做任何读数。
- `dht20_read` 的发送与接收超时
  均为 `TIMEOUT_MS`（1000 ms）除以
  `portTICK_PERIOD_MS`；`data[6]` 预置
  零值，读取失败时 `humidity` 与
  `temp_c` 不被赋值。
- `sample_task` 的 `humidity` 与
  `temp_c` 未初始化；只在
  `dht20_read` 返回 `ESP_OK` 时打印，
  失败只打印 `DHT20 read failed`。
  `vTaskDelay` 在成功或失败后都
  执行，实际周期包含一次触发与
  100 ms 等待。

### 换算与循环语义与边界

- `dht20_read` 的 `trigger` 为
  0x2C；发送失败直接返回 `ret`。
  `vTaskDelay` 固定 100 ms 后
  `i2c_master_transmit_receive` 以
  `NULL` 指针与长度 0 只读 6 字节；
  接收失败直接返回 `ret`。
- `h_raw` 以 `data[0] << 8 | data[1]`、
  `t_raw` 以 `data[2] << 8 | data[3]`
  组装；`data[4..5]` 丢弃。湿度以
  `(float)h_raw / 65535.0f * 100.0f`、
  温度以 `(float)t_raw / 65535.0f *
  200.0f - 50.0f` 换算，无范围钳制。
- `sample_task` 的 `humidity` 与
  `temp_c` 在循环内声明；打印格式
  为 `DHT20: humidity %.1f%%, temp %.1f C`。
  `vTaskDelay` 用
  `CONFIG_DHT20_SAMPLE_INTERVAL_MS`，
  在成功与失败后都执行。

## 接线
| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| DHT20 VCC | 3.3 V | — |
| DHT20 GND | GND | — |
| I2C SDA | GPIO 8 | `CONFIG_DHT20_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_DHT20_SCL_GPIO` |
| I2C 地址 | 0x68 | `CONFIG_DHT20_I2C_ADDR` |

I2C 频率默认 100000 Hz，采样周期默认 2000 ms。

### 引脚冲突提示

默认 SDA/SCL 为 GPIO 8/9；若板上已有 I2C
占用这些引脚，改 `CONFIG_DHT20_*_GPIO` 后
重新构建。总线内部上拉已启用。

## 预期行为

烧录后串口每 2 秒打印一次，例如：

```text
I (xxx) dht20: DHT20: humidity 45.0%, temp 24.0 C
```

### 预期输出示例

```text
DHT20 ready: addr 0x68, SDA GPIO 8, SCL GPIO 9
DHT20: humidity 45.0%, temp 24.0 C
```

## 构建

```bash
cd examples/esp32s3/dht20
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：串口确认温湿度读数周期与格式，并与环境实际温湿度
大致相符。

### 验证要点

- 每 2 秒打印一次；失败打印
  `DHT20 read failed`。
- 数值与环境大致相符；CRC 未校验，
  异常读数需结合触发等待排查。

## 状态

构建 VERIFIED（Round 7）。硬件读数未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
