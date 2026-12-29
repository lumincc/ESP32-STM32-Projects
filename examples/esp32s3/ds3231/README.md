# ds3231 — ESP32-S3

## 目的

演示 DS3231 RTC 经 I2C 的时间读写、双闹钟、方波、32 kHz
输出、温度与校准读取。

## 原理

DS3231 用 BCD 寄存器：0x00-0x06 为秒到年，0x08 控制，
0x0A 状态，0x0D 温度，0x0E/0x10 两组闹钟，0x2A 数字
校准。启动时把方波设为 1 Hz（IN1 低，RS1/RS0=11）、
关闭 32 kHz 输出，写双闹钟（Alarm1 每分钟、Alarm2 每
30 秒），然后每 1 秒读时间与温度。温度按 12 位有符号
值除以 16 换算。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_DS3231_I2C_FREQUENCY_HZ` | 100000 | 范围 10000–400000；读失败先降频排查 |
| `CONFIG_DS3231_I2C_ADDR` | 104 (0x68) | 范围 96–112 |
| `CONFIG_DS3231_PRINT_INTERVAL_MS` | 1000 | 范围 100–10000 |
| 超时 | 1000 ms | `reg_read`/`reg_write` 超时 |
| 方波 | 1 Hz（RS1/RS0=11） | 控制寄存器 0x08：`\|= 0x10`、`&= ~0x03`、`\|= 0x03` |
| 32 kHz 输出 | 关闭（IN1 低） | `ctrl &= ~0x04` |

### 寄存器表

| 寄存器 | 用途 |
| --- | --- |
| 0x00–0x06 | 秒、分钟、时、星期、日期、月、年（BCD） |
| 0x08 | 控制（方波/32 kHz） |
| 0x0A | 状态（OSC flag 位 0x04、温度就绪位 0x01） |
| 0x0D | 温度 MSB（12 位有符号，除以 16） |
| 0x0E | Alarm1（4 字节，秒/分/时/日） |
| 0x10 | Alarm2（3 字节，秒/分/时） |
| 0x2A | 数字校准字节 |
| 0x2B | 主机同步（本实例不写） |

`read_time` 读 0x00 起 7 字节并按 BCD 解码；小时
掩码 `0x3F`（去 12/24 小时位）。温度 `raw & 0x800`
时减 0x1000（符号扩展），再除以 16。

### 故障排查

- 时间错误：先用写时间（0x00–0x06）校准；
  本实例只读时间，不写时间。
- 温度 −999：读失败时返回 −999；先查
  I2C 时钟与接线。
- 方波无输出：查控制寄存器 RS1/RS0
  是否写为 11；IN1 低时方波为 1 Hz。
- 校准字节异常：0x2A 读失败时先查
  地址 0x68 与总线。

### 时间与温度语义与边界

- `read_time` 读 0x00 起 7 字节并按
  `from_bcd` 解码，年按 `2000 + from_bcd(buf[6])`
  打印；小时以 `buf[2] & 0x3F` 去掉 12/24
  小时位，星期取 `from_bcd(buf[3])`。读失败
  只打印 `Time read failed` 后返回，不打印
  时间行。
- `read_temperature` 把 MSB 与 LSB 高 4 位
  合成 12 位值；`raw & 0x800` 时减 0x1000
  符号扩展，再除以 16。读失败返回 −999，
  主循环只在 `temp > -100.0f` 时打印温度。
- `reg_write` 本地缓冲 8 字节，`len + 1 > 8`
  时返回 `ESP_ERR_INVALID_ARG`；Alarm1 写
  `{bcd(0), bcd(0), 0x04, 0x04}`、Alarm2 写
  `{bcd(30), 0x04, 0x04}`（`0x04` 为不关心
  位）。控制寄存器先读再改位（`|= 0x10`、
  `&= ~0x04`、`&= ~0x03`、`|= 0x03`）后写回。
  `REG_HOST_SYNC`（0x2B）只定义、不读写；
  时间只读、不写。

### 启动与报警语义与边界

- 启动顺序为先 `i2c_new_master_bus` 与
  `i2c_master_bus_add_device`，再读控制
  寄存器 0x08 改位后写回，读状态 0x0A
  打印，写 Alarm1（4 字节）与 Alarm2
  （3 字节），读数字校准 0x2A；每一步
  均用 `ESP_ERROR_CHECK`，失败即中止。
- `bcd` 以 `(v / 10 << 4) | (v % 10)` 编码，
  `from_bcd` 以 `(v >> 4) * 10 + (v & 0x0F)`
  解码；Alarm1 的 `{bcd(0), bcd(0), 0x04,
  0x04}` 与 Alarm2 的 `{bcd(30), 0x04,
  0x04}` 中的 `0x04` 为不关心位。
- 主循环先 `read_time` 再 `read_temperature`，
  打印间隔用 `CONFIG_DS3231_PRINT_INTERVAL_MS`，
  不含实际读耗时；`reg_read`/`reg_write`
  超时统一为 `TIMEOUT_MS / portTICK_PERIOD_MS`
  （1000 ms），`glitch_ignore_cnt` 为 7。

### 总线与换算语义与边界

- `app_main` 先建 I2C 总线（`I2C_NUM_0`，
  `glitch_ignore_cnt` 7、内部上拉），
  再以 7 位地址添加设备；两步均用
  `ESP_ERROR_CHECK`。`dev_handle` 为
  静态全局变量，`reg_read` 先发
  1 字节寄存器地址再读 `len` 字节；
  `reg_write` 的 `buf[8]` 首字节为
  寄存器地址，`len + 1 > 8` 时返回
  `ESP_ERR_INVALID_ARG`。
- `ctrl`、`status`、`cal` 均预置
  零值；控制寄存器改位顺序为
  `|= 0x10`、`&= ~0x04`、`&= ~0x03`、
  `|= 0x03`。`a1[4]` 与 `a2[3]` 以
  `bcd(0)`/`bcd(30)` 与 `0x04` 不关心
  位组成。状态打印以
  `(status & 0x04) != 0` 与
  `(status & 0x01) != 0` 取位。
- `read_time` 的 `buf[7]` 未初始化
  读后直接解码；`read_temperature`
  的 `raw` 以 `(uint16_t)buf[0] << 4 |
  buf[1] >> 4` 合成，`raw & 0x800` 时
  减 `0x1000`。主循环 `temp > -100.0f`
  才打印温度，`vTaskDelay` 在
  打印后执行。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| DS3231 VCC | 3.3 V | — |
| DS3231 GND | GND | — |
| I2C SDA | GPIO 8 | `CONFIG_DS3231_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_DS3231_SCL_GPIO` |
| I2C 地址 | 0x68 | `CONFIG_DS3231_I2C_ADDR` |

I2C 频率默认 100000 Hz，打印间隔默认 1000 ms。方波与
32 kHz 输出在 IN1/OUT 引脚上。

### 引脚冲突提示

默认 SDA/SCL 为 GPIO 8/9；若板上已有 I2C
占用这些引脚，改 `CONFIG_DS3231_*_GPIO` 后
重新构建。总线内部上拉已启用。

## 预期行为

烧录后串口每秒打印一次，例如：

```text
I (xxx) ds3231: 2026-12-28 20:32:10 weekday 1
I (xxx) ds3231: Temperature 24.5 C
```

### 预期输出示例

```text
DS3231 ready: addr 0x68, SDA GPIO 8, SCL GPIO 9
Status: OSC flag=0, temp sensor ready=1
Digital calibration byte 0x00
Square wave: 1 Hz (IN1 low, RS1/RS0=11), 32 kHz off (IN1 low)
2026-12-28 20:32:10 weekday 1
Temperature 24.5 C
```

## 构建

```bash
cd examples/esp32s3/ds3231
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认时间、温度打印；若时间错误，先用写时间
（0x00-0x06）校准。方波可用示波器或 GPIO 逻辑分析
确认 1 Hz。

### 验证要点

- 启动行确认地址与状态；每秒打印
  时间与温度。
- 方波 1 Hz 可用示波器或逻辑分析
  确认；32 kHz 输出关闭。

## 状态

构建 VERIFIED（Round 8）。硬件读数未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
