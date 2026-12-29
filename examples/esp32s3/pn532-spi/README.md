# pn532-spi — ESP32-S3

## 目的

演示 PN532 NFC 模块经 SPI 在被动模式下读卡 UID。

## 原理

本实例以纯 C 实现 PN532 SPI 帧协议：发送帧为
`00 FF FF LEN ~LEN D4 <cmd> ... ~checksum 00`，
接收帧以 `00 FF FF` 起头并校验 `LEN` 与
`~checksum`。启动时读固件版本（命令 0x02）确认
模块，再以 SAM 配置（0x14）进入被动模式；主循环
以 `InListPassiveTarget`（0x4A，1 个目标、0x00
桥接）轮询卡片，命中时打印 UID 字节。IRQ 引脚
只做电平轮询（等待 ACK 与响应），不注册中断。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_PN532_SPI_SCK_GPIO` | 16 | SPI 时钟 |
| `CONFIG_PN532_SPI_MISO_GPIO` | 2 | SPI 数据入 |
| `CONFIG_PN532_SPI_MOSI_GPIO` | 1 | SPI 数据出 |
| `CONFIG_PN532_SPI_SS_GPIO` | 14 | SPI 片选 |
| `CONFIG_PN532_SPI_IRQ_GPIO` | 47 | IRQ 轮询（运行时可改） |
| `CONFIG_PN532_SPI_CLOCK_HZ` | 1000000 | 范围 100000–1000000 |
| `CONFIG_PN532_SPI_POLL_INTERVAL_MS` | 500 | 范围 100–5000 |

### 模式切换与帧格式

PN532 模块须用 DIP 开关或跳线切换到 SPI 模式
（通常为 `SPI` 档，`I2C`/`UART` 档不可用）；
切换后重新上电。SPI 模式 0，片选由驱动
自动拉低。发送命令后先等 IRQ 拉高再读
ACK（`00 FF FF 00 FF 01`），随后读响应帧；
响应数据以 `D5` 起头，命令回显后为参数。

### 故障排查

- 固件读失败：先确认模块 DIP/跳线在 SPI 模式，
  再查 SCK/MOSI/MISO/SS 接线与上拉。
- 无 `Card UID`：确认卡片贴近天线；轮询间隔
  默认 500 ms，卡片移开后不重复打印同一 UID。
- 响应校验失败：`Response checksum mismatch`
  时先降 SPI 时钟到 100000 Hz 排查。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| PN532 VCC | 3.3 V | — |
| PN532 GND | GND | — |
| SPI SCK | GPIO 16 | `CONFIG_PN532_SPI_SCK_GPIO` |
| SPI MISO | GPIO 2 | `CONFIG_PN532_SPI_MISO_GPIO` |
| SPI MOSI | GPIO 1 | `CONFIG_PN532_SPI_MOSI_GPIO` |
| SPI SS | GPIO 14 | `CONFIG_PN532_SPI_SS_GPIO` |
| PN532 IRQ | GPIO 47 | `CONFIG_PN532_SPI_IRQ_GPIO` |

模块可用性未确认，硬件状态记 INCONCLUSIVE。

### 接线要点

- DIP/跳线须切换到 SPI 模式后重新上电；
  `I2C`/`UART` 模式下本实例无法通信。
- IRQ 只轮询电平；片选由 SPI 驱动管理。

## 预期行为

烧录后串口打印 SPI 引脚配置与固件版本，
随后每 500 ms 轮询；贴卡后打印 UID 字节。

### 预期输出示例

```text
PN532 SPI: SCK GPIO 16, MISO GPIO 2, MOSI GPIO 1, SS GPIO 14, IRQ GPIO 47, 1000000 Hz
PN532 firmware IC 32 version 01.06
Card UID (4 bytes):
  04
  A3
  5C
  21
```

## 构建

```bash
cd examples/esp32s3/pn532-spi
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认固件版本打印；贴一张卡，确认 UID
打印；移开卡片后不重复打印同一 UID。

### 验证要点

- 启动行确认 SPI 引脚与时钟；固件版本应可读。
- 贴卡后打印 `Card UID`；同一 UID 不重复打印。
- 无卡时轮询安静运行；固件读失败时
  打印 `check SPI mode jumpers`。

## 状态

构建 VERIFIED（Round 35，`pn532_spi.bin` 0x319e0
字节，0 warnings）。硬件未烧录验证，记
INCONCLUSIVE；PN532 模块可用性未确认，模式
切换与天线需在硬件上确认，未运行的验证
明说未运行。
