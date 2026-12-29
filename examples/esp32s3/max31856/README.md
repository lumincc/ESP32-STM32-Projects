# max31856 — ESP32-S3

## 目的

演示 MAX31856 SPI 热电偶转换器读取：热电偶温度、冷端（内部）
补偿温度与故障检测。

## 原理

MAX31856 用 SPI 模式 0（CPOL=0，CPHA=0，MSB 先行）访问寄存器。
时钟上限 5 MHz，默认 1 MHz。首字节为命令：读为
`0x80 | (reg << 1)`，写为 `reg << 1`，随后传输寄存器数据字节；
读时 MOSI 高阻。`spi_read_reg` 与 `spi_write_reg` 各用一次
`spi_device_polling_transmit`，命令字节拼在传输缓冲首位，读数据
取接收缓冲偏移一字节处。启动时向 CR0 写一次配置：故障检测开、
自动转换、配置的热电偶类型、配置的 50/60 Hz 滤波。之后每
`MAX31856_POLL_MS` 调用 `read_reading`，依次读 0x04、0x06 与
0x03，打印两路温度与故障状态。

### 寄存器表

| 寄存器 | 用途 |
| --- | --- |
| 0x00 | CR0 配置 |
| 0x01 | CR1 配置（本实例不写） |
| 0x02 | 故障掩码（本实例不写） |
| 0x03 | 故障状态 |
| 0x04 / 0x05 | 热电偶温度高 / 低字节 |
| 0x06 / 0x07 | 内部（冷端）温度高 / 低字节 |

### CR0 位布局

| 位 | 含义 |
| --- | --- |
| 7 | 故障检测，1 启用 |
| 6 | 转换模式，1 自动转换，0 手动 |
| 5:3 | 热电偶类型：000=K 001=J 010=T 011=N 100=S 101=E 110=B 111=R |
| 2:1 | 1-wire 上拉，00 禁用 |
| 0 | 50/60 Hz 滤波，1 为 60 Hz，0 为 50 Hz |

`CONFIG_MAX31856_TC_TYPE`（0–7）经查表映射到 CR0 位 5:3；
`CONFIG_MAX31856_FILTER_60HZ` 决定位 0。

### 温度换算

热电偶寄存器 bits 15:2 为有符号温度，步长 0.25 °C：
`value = (int16_t)((high << 8) | low) >> 2`，温度为
`value * 0.25`。右移为算术移位，符号由 bit 13 扩展。低字节
bit 1 为故障标志。内部寄存器 bits 15:4 为有符号温度，步长
0.0625 °C：`value = (int16_t)((high << 8) | low) >> 4`，温度
为 `value * 0.0625`。

### 故障位

故障状态寄存器 0x03：bit 7 热电偶开路（OC），bit 6 短路到
VDD，bit 5 短路到 GND，bit 4 过欠范围（同时出现在热电偶低
字节 bit 1），bit 3 TJC 故障，bit 2 TCG 故障，bit 1 保留，
bit 0 偏置故障。任一故障状态位或热电偶低字节 bit 1 置位时
打印逐位警告。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| MAX31856 VCC | 3.3 V | — |
| MAX31856 GND | GND | — |
| SPI SCK | GPIO 12 | `CONFIG_MAX31856_SCK_GPIO` |
| SPI MOSI | GPIO 11 | `CONFIG_MAX31856_MOSI_GPIO` |
| SPI MISO | GPIO 13 | `CONFIG_MAX31856_MISO_GPIO` |
| SPI CS | GPIO 10 | `CONFIG_MAX31856_CS_GPIO` |

热电偶探头接 MAX31856 的 +IN/−IN 引脚。SPI 时钟默认
1000000 Hz，范围 100000–5000000 Hz。引脚默认 10–13，
无厂商板绑定，改 `CONFIG_MAX31856_*_GPIO` 后重新构建。

## 预期行为

烧录后串口先打印启动行，随后每 1000 ms 打印一次，例如：

```text
I (xxx) max31856: MAX31856 ready: SCK GPIO 12, MOSI 11, MISO 13, CS 10, 1000000 Hz, type 0, 60 Hz filter, poll 1000 ms
I (xxx) max31856: thermocouple=25.25 C internal=24.50 C fault=0x00
```

有故障时，温度行之后逐条打印 `Fault: <名称> (status bit N)`；
仅热电偶低字节 bit 1 置位时打印
`Fault: thermocouple register fault bit (low byte bit 1)`。

## 构建

```bash
cd examples/esp32s3/max31856
source ~/esp/esp-idf/export.sh
idf.py fullclean
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认启动行引脚与类型；温度行每秒刷新，`internal`
接近环境温度，`fault` 为 0x00；断开热电偶探头时应出现
`Fault: thermocouple open (status bit 7)`。可用
`tools/serial-echo-check.py` 检查回显。

## 状态

构建 VERIFIED：`idf.py fullclean && idf.py build` 成功，
退出码 0，`warning:` 出现 0 次，`max31856.bin` 大小
0x313e0 字节（201696 字节）。硬件行为 INCONCLUSIVE，未烧录
任何硬件，未运行硬件验证。
