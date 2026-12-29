# i2c — ESP32-S3

## 目的

演示 I2C 总线扫描,打印发现的设备地址。

## 原理

使用 `driver/i2c_master.h` 的 I2C 主机驱动。`app_main` 用
`i2c_new_master_bus` 在 I2C_NUM_0 上创建总线(内部上拉、100
kHz),然后循环里用 `i2c_master_probe` 逐个探测地址 0x20 到
0x7F,发现响应就用 `ESP_LOGI` 打印地址,扫描完成后汇总。
关键参数:SDA 默认 GPIO 8,SCL 默认 GPIO 9,频率 100000 Hz,
扫描间隔 10000 ms,探测超时 50 ms。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_I2C_FREQUENCY_HZ` | 100000 | 范围 10000–1000000 |
| `CONFIG_I2C_SCAN_INTERVAL_MS` | 10000 | 范围 1000–60000 |
| 扫描范围 | 0x20–0x7F | `SCAN_MIN_ADDR`/`SCAN_MAX_ADDR` |
| 探测超时 | 50 ms | `PROBE_TIMEOUT_MS` |
| 总线 | I2C_NUM_0 | 内部上拉已启用 |

`scan_bus` 逐地址 `i2c_master_probe`；命中打印
`Found device at 0x%02X` 并计数；无命中打印
`No devices found`，有命中打印 `Scan complete: N device(s) found`。

### 故障排查

- 无器件：打印 `No devices found in 0x20-0x7F`；
  无器件时属正常，不证明总线无器件。
- 已知器件不出现：确认 SDA/SCL 接线
  与 GND 共地；地址在 0x20–0x7F 范围内。
- 扫描不打印：先确认总线初始化成功；
  启动行应打印 `I2C bus ready`。

### 探测语义与边界

- `i2c_master_probe` 只做地址探测，
  不读寄存器；命中只表示地址被应答。
- 扫描范围 0x20–0x7F 不含保留地址
  （0x00–0x1F 与 0x80–0xFF）；器件
  地址超出范围时不会被发现。
- 每地址探测超时 50 ms；总线挂起
  时单轮扫描耗时上限约 96 × 50 ms。
- 内部上拉已启用；外部上拉过多时
  先查总线负载。

### 扫描循环语义与边界

- `scan_bus` 从 `SCAN_MIN_ADDR` 0x20 到
  `SCAN_MAX_ADDR` 0x7F 逐地址（共 96 个）
  调用 `i2c_master_probe`；`ret != ESP_OK`
  时直接跳过，不区分超时与 NACK；命中
  只打印地址并计数，汇总时 `found == 0`
  打印 `No devices found`，否则打印
  `Scan complete`。
- `PROBE_TIMEOUT_MS` 为 50，单轮最坏
  耗时约 96 × 50 ms；扫描间隔
  `CONFIG_I2C_SCAN_INTERVAL_MS` 在每轮
  `scan_bus` 返回后才延迟，不含扫描
  耗时。`app_main` 只创建总线，不创建
  设备句柄；`glitch_ignore_cnt` 为 7，
  内部上拉已启用。

### 启动语义与边界

- `app_main` 只 `i2c_new_master_bus`，打印
  `I2C bus ready` 后进入 `while (1)` 循环；
  无设备句柄创建，`bus_config` 用
  `I2C_NUM_0`、`I2C_CLK_SRC_DEFAULT`、
  `glitch_ignore_cnt` 7 与内部上拉。
- `scan_bus` 以 `SCAN_MIN_ADDR` 0x20 到
  `SCAN_MAX_ADDR` 0x7F 逐地址调用
  `i2c_master_probe`，`PROBE_TIMEOUT_MS`
  为 50；命中打印地址并计数，
  `found == 0` 时打印 `No devices found`，
  否则打印 `Scan complete`。
- 扫描间隔 `CONFIG_I2C_SCAN_INTERVAL_MS`
  在每轮 `scan_bus` 返回后 `vTaskDelay`；
  实际周期含扫描耗时；`app_main` 不
  创建任务，扫描与打印都在 `app_main`
  中。

### 配置与探测语义与边界

- `bus_config` 的 `i2c_port` 为
  `I2C_NUM_0`、`sda_io_num` 与
  `scl_io_num` 取 `CONFIG_I2C_SDA_GPIO`
  与 `CONFIG_I2C_SCL_GPIO`、
  `clk_source` 为 `I2C_CLK_SRC_DEFAULT`、
  `glitch_ignore_cnt` 为 7、内部
  上拉已启用。`bus_handle` 声明在
  `ESP_ERROR_CHECK` 之后使用。
- `scan_bus` 的 `found` 初值 0；
  `addr` 以 `int` 从 `SCAN_MIN_ADDR`
  递增到 `SCAN_MAX_ADDR`。`i2c_master_probe`
  的第三个参数为 `PROBE_TIMEOUT_MS`
  （50）。命中时打印地址并 `found++`；
  `found == 0` 打印 `No devices found
  in 0x%02X-0x%02X`，否则打印
  `Scan complete: %d device(s) found`。
- `app_main` 的启动日志打印在
  `i2c_new_master_bus` 之后；循环先
  打印 `Scanning ...` 再 `scan_bus`，
  `vTaskDelay` 在扫描返回后执行，
  实际周期包含扫描耗时。

## 接线

不需要外部器件即可构建和运行扫描;有 I2C 器件时按其手册接线。
无器件时扫描结果记 INCONCLUSIVE,不证明总线无器件。

| 信号 | 默认 | 可配置项 |
| --- | --- | --- |
| SDA | GPIO 8 | `CONFIG_I2C_SDA_GPIO` |
| SCL | GPIO 9 | `CONFIG_I2C_SCL_GPIO` |
| 频率 | 100000 Hz | `CONFIG_I2C_FREQUENCY_HZ` |
| 扫描间隔 | 10000 ms | `CONFIG_I2C_SCAN_INTERVAL_MS` |

器件的 SDA 接 GPIO 8,SCL 接 GPIO 9,GND 共地。用
`idf.py menuconfig` 在 *I2C Scan Configuration* 里改引脚、频率
或间隔,或直接编辑 `sdkconfig.defaults`。

### 接线要点

- 器件 SDA→GPIO 8、SCL→GPIO 9、
  GND 共地；内部上拉已启用。

## 预期行为

烧录后,每 10 秒打印一次扫描,例如:

```text
I (xxx) i2c_scan: Scanning 0x20-0x7F...
I (xxx) i2c_scan: Found device at 0x48
I (xxx) i2c_scan: Scan complete: 1 device(s) found
```

无器件时打印 `No devices found in 0x20-0x7F`。

### 预期输出示例

```text
I2C bus ready: SDA GPIO 8, SCL GPIO 9, 100000 Hz
Scanning 0x20-0x7F...
No devices found in 0x20-0x7F
```

## 构建

```bash
cd examples/esp32s3/i2c
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`,已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行:

```bash
idf.py flash monitor
```

验证:串口周期打印扫描结果;接上已知地址的器件时,地址应在
日志中出现。

### 验证要点

- 每 10 秒打印一次扫描；命中打印
  地址，汇总打印计数。
- 接上已知地址的器件时，地址
  应出现在日志中。

## 状态

构建 VERIFIED(Round 3)。硬件扫描未烧录验证,记
INCONCLUSIVE,未运行的验证明说未运行。
