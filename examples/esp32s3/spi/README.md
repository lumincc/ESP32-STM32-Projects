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

## 预期行为

烧录后,每 5000 ms 打印一次自检,例如:

```text
I (xxx) spi_loopback: TX: 00 01 02 03 ... (16 bytes)
I (xxx) spi_loopback: RX: 00 01 02 03 ... (16 bytes)
I (xxx) spi_loopback: Loopback OK: RX matches TX (MOSI wired to MISO)
```

无跳线时打印 mismatch 行并注明 INCONCLUSIVE。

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

## 状态

构建 VERIFIED(Round 4)。硬件回环未烧录验证,记
INCONCLUSIVE,未运行的验证明说未运行。
