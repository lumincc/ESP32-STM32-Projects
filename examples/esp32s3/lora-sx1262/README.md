# lora-sx1262 — ESP32-S3

## 目的

演示 SX1262 LoRa 收发：`sender` 每 2 秒发一帧，`receiver`
轮询 DIO1 并打印接收数据、RSSI 与 SNR。

## 原理

纯 C 驱动 `sx1262.c`，通过 SPI2（默认 SCK 12、MOSI 11、
MISO 13、CS 10）发送命令：复位、Stand-by、设频率
（默认 868 MHz）、LoRa 包类型、调制参数（SF7、125 kHz、
CR 4/5）、包参数、发送/接收。发送把数据写入缓冲后
`SET_TX`，等待 DIO1；接收以 `SET_RX` 轮询 DIO1，命中
中断后读包长、缓冲、RSSI、SNR。发送端与接收端共用
同一频率、调制与包参数。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_LORA_FREQ_MHZ` | 868 | EU 频段；范围 433–923；两端必须一致 |
| `CONFIG_LORA_TX_INTERVAL_MS` | 2000 | sender 发帧间隔；范围 100–60000 |
| SPI 时钟 | 1000000 Hz | `sx1262_init` 固定；模式 0 |
| 调制参数 | SF7, 125 kHz, CR 4/5 | `mod` 数组 {0x01, 0x07, 0x00, 0x04} |
| 包参数 | header 0x0C, length 1, CRC 0x00 | `pktp` 数组 {0x0C, 0x00, 0x00, 0x01, 0x00} |
| BUSY 超时 | 1000000 us | `wait_busy` 每 1 ms 轮询 |
| DIO1 超时 | 500000 us | sender 发送等待；receiver 轮询无超时 |

### 命令与流程

| 命令 | 值 | 用途 |
| --- | --- | --- |
| 0x82 | 0x00 | Stand-by |
| 0x20 | 4 字节大端频率 | 设频率 |
| 0x40 | 0x00 | LoRa 包类型 |
| 0x51 | 0x00 | RF 输出 |
| 0x5B | 0x00, 0x00 | 缓冲基址 |
| 0x8C | mod 参数 | 调制参数 |
| 0x8D | pktp 参数 | 包参数 |
| 0x09 | 起始地址 + 长度 | 发送 (sender) |
| 0x08 | 起始地址 + 长度 | 接收 (receiver) |
| 0x0E | 数据 | 写缓冲 (sender) |
| 0x10 | 偏移 | 读缓冲字节 (receiver) |
| 0x11 / 0x17 / 0x1D | — | 包长 / RSSI / SNR (receiver) |
| 0x15 / 0x1B | — | 读 IRQ / 清 IRQ |

`sx1262_init` 先复位（低 10 ms、抬高后等 10 ms），
再依次配置；最后 `GET_VERSION` 打印版本。sender 的
`sx1262_tx` 写缓冲后 `SET_TX` 并等 DIO1；receiver 的
`sx1262_rx_poll` 以 `SET_RX` 轮询，IRQ 0x10 表示
收到，读包长、逐字节读缓冲（上限 64 字节）、读
RSSI/SNR。

### 故障排查

- 无 `RX:`：确认两端频率、引脚与调制参数一致；
  BUSY 超时打印 `BUSY timeout`，先查接线。
- 发送 DIO1 超时：打印 `TX DIO1 timeout`；查
  DIO1 接线与频率配置。
- 版本打印异常：`GET_VERSION` 读失败时先查
  SPI 时钟与复位脉冲。
- RSSI/SNR 异常：receiver 只在 IRQ 0x10 时读
  RSSI/SNR；无包时不打印。

### 收发语义与边界

- `sx1262_tx` 先写缓冲（`CMD_WRITE_BUFFER` 0x0E，
  数据后接 `SET_TX` `{0x00, len}`），再等 DIO1
  抬高，上限 500000 us（500 ms），每 1 ms 轮询；
  超时打印 `TX DIO1 timeout` 后仍读 IRQ 并清 IRQ，
  无论成功与否都返回 0。sender 的 `TX` 日志在
  `sx1262_tx` 返回后打印，与 DIO1 是否超时无关。
- `spi_cmd` 的本地缓冲固定 32 字节且
  `max_transfer_sz` 也是 32，所以单次命令载荷
  上限 31 字节；sender 的 `hello %d` 短消息在此
  上限内。`spi_cmd_read` 固定发送 16 位、取
  `rx[1]`，`len` 参数被忽略。
- receiver 的 `sx1262_rx_poll` 以 `SET_RX` `{0x00,
  0x00}` 进入接收后无超时地等 DIO1（每 10 ms
  轮询）；仅当 IRQ 的 `0x10` 位置位时读包长，
  再逐字节读缓冲，上限 `min(len, 64)` 字节；
  RSSI 取 `GET_RSSI` 的字节后取负数，SNR 按
  `int8_t` 有符号解释；非 `0x10` IRQ 直接清 IRQ。
  receiver 的 `sx1262_tx` 为空实现，返回 0。
- `sx1262_init` 的 sender 版额外写 `SET_TX_PARAMS`
  `{0x01, 0x1E}`，receiver 版没有这一条；`BUSY`
  等待上限 1000000 us、每 1 ms 轮询，超时只打印
  `BUSY timeout` 后继续。频率以大端 Hz 编码写入。
  receiver 中 `CMD_GET_VERSION` 与 `CMD_SET_RX`
  同为 0x08，靠读/写事务区分。

### 初始化与任务语义与边界

- 两端 `sx1262_init` 的顺序相同（复位、Stand-by、
  频率、包类型、RF 输出、缓冲基址、调制、包
  参数、版本读），sender 版多写 `SET_TX_PARAMS`
  `{0x01, 0x1E}`；`spi_cmd` 与 `spi_cmd_read` 的
  每次调用后都 `wait_busy`，`queue_size` 为 1，
  事务串行执行。
- sender 的 `app_main` 以 `snprintf` 生成
  `hello %d` 后立即 `sx1262_tx`，间隔为
  `CONFIG_LORA_TX_INTERVAL_MS`；receiver 的
  `app_main` 用 `buf[64]`、`len` 接收，
  `len > 0` 时打印 `RX: %.*s`，空轮不打印。
  receiver 的 `read_buffer_byte` 以 24 位事务
  取 `rx[2]`；`CMD_GET_RSSI` 字节直接取负
  数，`CMD_GET_SNR` 以 `int8_t` 解释。
- `sx1262_init` 复位脉冲为低 10 ms、抬高后
  等 10 ms；`spi_bus_initialize` 用
  `SPI_DMA_CH_AUTO`，`max_transfer_sz` 32。
  `cfg` 为静态全局，两端各自保存一份。

### 事务与全局语义与边界

- `spi_cmd` 以 `buf[0] = cmd` 加数据拼接，
  长度为 `(n + 1) * 8`，`n` 为 0 时只
  发送命令字节；`spi_cmd_read` 固定发送
  `{cmd, 0x00}`、读 16 位并取 `rx[1]`，
  `len` 参数被忽略。两函数每次传输后
  都 `wait_busy`；`wait_busy` 以
  `esp_timer_get_time` 判定 1000000 us
  超时，超时只打印 `BUSY timeout` 后
  继续，不返回错误。
- `handle` 与 `cfg` 均为静态全局，
  `sx1262_init` 先保存 `cfg` 再建 SPI
  总线（`SPI2_HOST`、模式 0、1 MHz、
  队列 1），然后设 RESET 输出、
  BUSY/DIO1 输入。`sx1262_tx` 的
  `dev` 参数被忽略，`sx1262_rx_poll`
  的 `dev` 参数同样被忽略；`sx1262_tx`
  无论 DIO1 是否超时都返回 0。
- 频率编码以 `freq_mhz * 1000000UL`
  大端写入 4 字节；`SET_TX` 的参数
  为 `{0x00, len}`，`SET_RX` 为
  `{0x00, 0x00}`。receiver 的
  `read_buffer_byte` 发送 24 位并取
  `rx[2]`，逐字节读包，`len` 与
  64 的取小决定读取上限。

### 任务与缓冲语义与边界

- sender 的 `app_main` 以栈默认
  运行，`msg[32]` 预置零值；
  `snprintf` 格式为 `hello %d`，
  `count` 初值 0，每轮递增。
  `sx1262_tx` 返回后打印 `TX %s`；
  `vTaskDelay` 用
  `CONFIG_LORA_TX_INTERVAL_MS`，
  在发送后执行。
- receiver 的 `app_main` 的 `buf[64]`
  与 `len` 未初始化读后使用；
  `sx1262_rx_poll` 以 `SET_RX`
  `{0x00, 0x00}` 进入接收后无超时
  等 DIO1，`irq & 0x10` 时才读
  包长与缓冲；`len > 0` 时打印
  `RX: %.*s`，空轮不打印。
- `spi_cmd` 的 `buf[32]` 首字节
  为命令，`n > 0` 时 `memcpy`
  数据；`length` 为 `(n + 1) * 8`。
  `spi_cmd_read` 的 `tx[2]` 为
  `{cmd, 0x00}`，`rx[2]` 预置零值。
  `wait_busy` 的 `start` 以
  `esp_timer_get_time` 取值，
  超时只打印 `BUSY timeout`。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| SX1262 VCC | 3.3 V | — |
| SX1262 GND | GND | — |
| SPI SCK | GPIO 12 | `CONFIG_LORA_SCK_GPIO` |
| SPI MOSI | GPIO 11 | `CONFIG_LORA_MOSI_GPIO` |
| SPI MISO | GPIO 13 | `CONFIG_LORA_MISO_GPIO` |
| SPI CS | GPIO 10 | `CONFIG_LORA_CS_GPIO` |
| SX1262 RESET | GPIO 14 | `CONFIG_LORA_RESET_GPIO` |
| SX1262 BUSY | GPIO 15 | `CONFIG_LORA_BUSY_GPIO` |
| SX1262 DIO1 | GPIO 16 | `CONFIG_LORA_DIO1_GPIO` |

频率默认 868 MHz（EU 频段）；发送间隔默认 2000 ms。
两块板须用相同引脚配置。

### 接线要点

- 两块板共用同一引脚配置与频率；任一端
  改配置需同步另一端。
- RESET/BUSY/DIO1 为 GPIO 驱动/读数；
  BUSY 输入、DIO1 输入、RESET 输出。

## 预期行为

发送端串口每 2 秒打印 `TX hello N`；接收端收到后打印
`RX: hello N` 与 RSSI/SNR。

### 预期输出示例

```text
SX1262 version 0x10, freq 868 MHz
TX hello 0
RX 8 bytes, RSSI -42 dBm, SNR 9
RX: hello 0
```

## 构建

```bash
cd examples/esp32s3/lora-sx1262/sender
source ~/esp/esp-idf/export.sh
idf.py build
```

接收端同理，目录为 `examples/esp32s3/lora-sx1262/receiver`。
目标为 `esp32s3`，已写在各自 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行，两块板分别烧录：

```bash
idf.py flash monitor
```

验证：发送端每 2 秒发帧，接收端打印 `RX:` 与 RSSI/SNR；
检查频率与引脚一致。

### 验证要点

- 启动行确认版本与频率；发送端每 2 秒
  一帧，接收端每帧打印 `RX:` 与 RSSI/SNR。
- 两端频率、引脚与调制参数必须一致；
  否则无 `RX:`。

## 状态

构建 VERIFIED（Round 9，sender 与 receiver）。硬件收发
未烧录验证，记 INCONCLUSIVE，未运行的验证明说未运行。
