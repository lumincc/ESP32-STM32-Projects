# bme68x — ESP32-S3

## 目的

演示 BME680/BME688 四合一环境传感器经 I2C 读取芯片
ID、校准块与原始测量数据。

## 原理

本实例用 I2C master（`CONFIG_BME68X_I2C_FREQUENCY_HZ`
默认 100000 Hz）访问 BME68x。启动时读寄存器 0x60
（BME680 期望 0xD1、BME688 期望 0xD3），然后读
连续校准块 0x10–0x5F（80 字节：湿度、气体与
温压补偿），写寄存器 0x75（湿度使能）与 0x74
（温压气体测量使能 0x13）。主循环每
`CONFIG_BME68X_SAMPLE_INTERVAL_MS`（默认 1000 ms）
读状态 0x1F 与数据 0x33 起的 12 字节，并以
`read_u32le` 解出原始压力、温度、湿度与气体
数值。独立实现重写，参考 MIT 的
`mauriciobarroso/bme68x_lib`；上游 README 仅含
许可证、无接线说明，故 I2C 地址与寄存器依据
Bosch 数据手册核实。补偿公式与气体电阻换算
未实现，串口只报告原始值。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_BME68X_ADDR` | 119 (0x77) | SDO 高；范围 118–119，SDO 低用 118 (0x76) |
| `CONFIG_BME68X_I2C_FREQUENCY_HZ` | 100000 | 范围 10000–400000；读失败先降频排查 |
| `CONFIG_BME68X_SAMPLE_INTERVAL_MS` | 1000 | 范围 500–10000 |
| 超时 | 1000 ms | `reg_read`/`reg_write` 的 I2C 超时 |
| 校准块 | 0x10–0x5F，80 字节 | 只打印前 8 字节；完整解析未实现 |

### 寄存器表

| 寄存器 | 用途 |
| --- | --- |
| 0x60 | 芯片 ID（0xD1 = BME680，0xD3 = BME688） |
| 0x10–0x5F | 校准块（80 字节连续读） |
| 0x75 | 湿度使能（写 0x01） |
| 0x74 | 测量使能（写 0x13：温压气体） |
| 0x1F | 状态（每轮读 1 字节） |
| 0x33 | 数据区（读 12 字节） |

数据区按小端 24 位解码：偏移 0 压力、3 温度、
6 湿度、9 气体；`read_u32le` 只取低 3 字节。

### 故障排查

- 芯片 ID 不符：先查 SDO 与 `CONFIG_BME68X_ADDR`
  （SDO 高 0x77、SDO 低 0x76）。
- 校准读失败：打印 `Calibration read failed`；
  先查 I2C 时钟与接线，再查地址。
- 原始值恒定：测量未使能或状态未就绪；
  确认 0x75/0x74 已写，采样间隔不小于 500 ms。
- 想要物理量：补偿公式与气体电阻换算未
  实现；本实例只报告原始值。

### 数据语义与边界

- `read_u32le` 只取低 3 字节（24 位）；
  数据区偏移 0/3/6/9 分别为压力、
  温度、湿度、气体；高字节不读。
- 状态寄存器 0x1F 每轮只读 1 字节，
  不做就绪位判断；读失败时打印
  `Sample read failed`。
- 校准块只打印前 8 字节；完整解析
  与补偿公式未实现。
- 测量使能写 0x75 = 0x01、0x74 = 0x13
  后无等待；首轮采样可能未就绪。

### 启动与采样语义与边界

- 芯片 ID 读失败直接 `ESP_ERROR_CHECK`
  中止；校准块读失败只打印
  `Calibration read failed` 并继续。`reg_write`
  本地缓冲固定 2 字节（寄存器 + 值）。
- 测量使能顺序为先写 `REG_CTRL_HUM`
  0x01、再写 `REG_CTRL_MEAS` 0x13，两次
  均用 `ESP_ERROR_CHECK`；写后无等待。
- 主循环先读状态 0x1F、再读数据 0x33
  的 12 字节；任一失败打印
  `Sample read failed` 并跳过本轮；状态
  字节只打印、不做就绪位判断。
- `read_u32le` 的高字节（第 4 字节）
  不读，数据区 12 字节恰好被 4 个
  24 位字段耗尽。

### 总线与配置语义与边界

- `app_main` 先建 I2C 总线（`I2C_NUM_0`，
  `glitch_ignore_cnt` 7、内部上拉），
  再以 7 位地址添加设备；两步均用
  `ESP_ERROR_CHECK`，失败即中止。
- `reg_read` 先发 1 字节寄存器地址再读
  `len` 字节；`reg_write` 发 2 字节；
  两者超时均为 `TIMEOUT_MS`（1000 ms）
  除以 `portTICK_PERIOD_MS`。
- 芯片 ID 只打印期望值（0xD1/0xD3），
  不与期望做比对；不符时仍继续
  校准与使能流程。校准数组预置
  零值，读成功后只打印前 8 字节。
- 主循环的 `vTaskDelay` 在读成功或
  失败后都执行，实际周期包含
  两次 I2C 读取耗时。

### 字段与循环语义与边界

- `reg_write` 的 `buf[2]` 依次为
  寄存器与值；`reg_read` 先发
  1 字节寄存器地址再读 `len` 字节。
  `dev_handle` 为静态全局变量，
  `bus_handle` 在 `app_main` 内声明。
  `chip_id`、`calib[80]` 与
  `status`、`data[12]` 均预置零值；
  `calib` 读成功后只打印
  `calib[0]` 至 `calib[7]`。
- `read_u32le` 以 `data[offset]`、
  `data[offset + 1] << 8` 与
  `data[offset + 2] << 16` 组装；
  偏移 0/3/6/9 对应压力、温度、
  湿度、气体。`ESP_LOGI` 的
  `%u` 以 `read_u32le` 的返回值
  打印，不做符号或范围检查。
- 主循环 `status` 读与 `data` 读
  用 `||` 串联，任一失败打印
  `Sample read failed` 并跳过打印；
  成功时 `status` 只打印、不判断
  就绪位。`vTaskDelay` 在成功与
  失败后都执行。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| I2C SDA | GPIO 8 | `CONFIG_BME68X_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_BME68X_SCL_GPIO` |
| VCC | 3.3 V | — |
| GND | GND | — |
| SDO | 接 VDD 或 GND | — |

I2C 地址由 SDO 决定：SDO 高为 0x77（默认，
`CONFIG_BME68X_ADDR` 119），SDO 低为 0x76
（`CONFIG_BME68X_ADDR` 118）。模组可用性未确认。

### 引脚冲突提示

默认 SDA/SCL 为 GPIO 8/9；若板上已有 I2C
占用这些引脚，改 `CONFIG_BME68X_*_GPIO` 后
重新构建。总线内部上拉已启用。

## 预期行为

烧录后串口打印 `Chip ID 0xD1`（或 0xD3）与
校准块前 8 字节，随后每 1 秒打印状态与原始
压力/温度/湿度/气体数值。原始值随环境变化，
补偿后的物理量未输出。

### 预期输出示例

```text
Chip ID 0xD1 (0xD1=BME680, 0xD3=BME688), addr 0x77
Calibration block 0x10..0x5F first 8 bytes: 12 34 56 78 9A BC DE F0
Measurement enabled (temperature, pressure, humidity, gas)
Status 0x08, raw pressure 123456, raw temperature 987654, raw humidity 12345, raw gas 0
```

## 构建

```bash
cd examples/esp32s3/bme68x
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认芯片 ID 与校准块可读、原始数值随
温度/湿度变化；若 ID 不符，先查 SDO 与
`CONFIG_BME68X_ADDR`。

### 验证要点

- 启动行确认芯片 ID 与地址；校准块前 8 字节
  应可读。
- 原始数值随环境变化；物理量（温压/湿度/
  气体电阻）未输出，属预期。
- 采样间隔默认 1000 ms；读失败打印
  `Sample read failed`。

## 状态

构建 VERIFIED（Round 15）。硬件未烧录验证，记
INCONCLUSIVE；模组可用性未确认，补偿公式
未实现，未运行的验证明说未运行。
