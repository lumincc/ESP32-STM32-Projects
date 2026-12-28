# spi — ESP32-S3

## 目的

演示 SPI 传输自检:在无器件时,用回环把发送的字节与接收的字节
对比,验证 SPI 总线。

## 原理

使用 `driver/spi_master.h` 的 SPI 主机驱动。`app_main` 用
`spi_bus_initialize` 在 SPI2 上初始化总线,再用
`spi_bus_add_device` 添加一个 CS 引脚为 GPIO 10 的设备。循环里
`run_self_test` 用 `spi_device_polling_transmit` 发送一个 16
字节已知模式并同时接收,逐字节比对 TX 与 RX,用 `ESP_LOGI`
打印结果。关键参数:模式 0、SPI2、1 MHz、CS GPIO 10、测试
间隔默认 5000 ms。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_SPI_CLOCK_HZ` | 1000000 | 范围 100000–16000000 |
| `CONFIG_SPI_TEST_INTERVAL_MS` | 5000 | 范围 1000–60000 |
| 测试模式 | 16 字节 | `00 01 02 03 55 AA FF 10 20 30 40 50 6A 96 DE AD` |
| 总线 | SPI2, 模式 0 | `max_transfer_sz` 64 |

`run_self_test` 以 `length` 与 `rxlength` 各 128 bits
同时收发；逐字节比对，`mismatches == 0` 时打印
`Loopback OK`，否则打印 mismatch 并注明 INCONCLUSIVE。

### 故障排查

- mismatch：先确认 MOSI（GPIO 11）接 MISO
  （GPIO 9）跳线；无跳线时读数是开路
  MISO 的读数，记 INCONCLUSIVE。
- 无 `Loopback OK`：查 CS 与时钟；
  先降 SPI 时钟排查时序。
- 无自检日志：启动行应打印引脚与频率。

### 传输语义与边界

- 单次传输 `length` 与 `rxlength` 各
  128 bits；`spi_device_polling_transmit`
  同步收发，CS 在传输期间拉低。
- `max_transfer_sz` 64 字节；测试模式
  16 字节在上限内。
- 模式 0（CPOL/CPHA 低）；改模式时
  需同步 `mode` 与器件要求。
- `queue_size` 1：只允许一个待处理
  事务；循环间隔 5000 ms 避免队列
  拥堵。

## 接线

不需要外部器件即可构建和运行自检;要得到"回环 OK"结果,需要
把 MOSI 与 MISO 用跳线连接。

| 信号 | 默认 | 可配置项 |
| --- | --- | --- |
| MOSI | GPIO 11 | `CONFIG_SPI_MOSI_GPIO` |
| MISO | GPIO 9 | `CONFIG_SPI_MISO_GPIO` |
| SCK | GPIO 12 | `CONFIG_SPI_SCK_GPIO` |
| CS | GPIO 10 | `CONFIG_SPI_CS_GPIO` |
| 频率 | 1000000 Hz | `CONFIG_SPI_CLOCK_HZ` |
| 测试间隔 | 5000 ms | `CONFIG_SPI_TEST_INTERVAL_MS` |

跳线:GPIO 11(MOSI)接 GPIO 9(MISO)。无跳线时接收到的字节是
开路 MISO 线的读数,日志会报告 mismatch,这记 INCONCLUSIVE,
不证明总线正常。用 `idf.py menuconfig` 在 *SPI Loopback
Configuration* 里改引脚、频率或间隔,或直接编辑
`sdkconfig.defaults`。

### 接线要点

- 跳线 MOSI（GPIO 11）→ MISO（GPIO 9）；
  CS 单独拉低。

## 预期行为

烧录后,每 5000 ms 打印一次自检,例如:

```text
I (xxx) spi_loopback: TX: 00 01 02 03 ... (16 bytes)
I (xxx) spi_loopback: RX: 00 01 02 03 ... (16 bytes)
I (xxx) spi_loopback: Loopback OK: RX matches TX (MOSI wired to MISO)
```

无跳线时打印 mismatch 行并注明 INCONCLUSIVE。

### 预期输出示例

```text
SPI2 self-test: MOSI GPIO 11, MISO GPIO 9, SCK GPIO 12, CS GPIO 10, 1000000 Hz
TX: 00 01 02 03 ... (16 bytes)
RX: 00 01 02 03 ... (16 bytes)
Loopback OK: RX matches TX (MOSI wired to MISO)
```

## 构建

```bash
cd examples/esp32s3/spi
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`,已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行:

```bash
idf.py flash monitor
```

验证:接上 MOSI 到 MISO 跳线后,日志应打印 `Loopback OK`;断开
跳线后应打印 mismatch。

### 验证要点

- 接跳线时打印 `Loopback OK`；断开
  时打印 mismatch。

## 状态

构建 VERIFIED(Round 4)。硬件回环未烧录验证,记
INCONCLUSIVE,未运行的验证明说未运行。
