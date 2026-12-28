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

## 预期行为

发送端串口每 2 秒打印 `TX hello N`；接收端收到后打印
`RX: hello N` 与 RSSI/SNR。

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

## 状态

构建 VERIFIED（Round 9，sender 与 receiver）。硬件收发
未烧录验证，记 INCONCLUSIVE，未运行的验证明说未运行。
