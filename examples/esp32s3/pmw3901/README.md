# pmw3901 — ESP32-S3

## 目的

演示 PMW3901 光流传感器经 SPI2 读取运动增量。

## 原理

PMW3901 用 SPI 寄存器：0x0D 为 Product ID（应为 0xA3），
0x02 为 Motion，0x04/0x05 为 Delta X 低/高字节，0x06/0x07
为 Delta Y 低/高字节。`read_reg` 以地址 | 0x80 发送读命令，
再发一个字节取回数据；Delta 按有符号 16 位拼接。主循环
以 50 Hz 读一帧运动与增量，每 200 ms 打印一次。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| PMW3901 VCC | 3.3 V | — |
| PMW3901 GND | GND | — |
| SPI SCK | GPIO 12 | `CONFIG_PMW3901_SCK_GPIO` |
| SPI MOSI | GPIO 11 | `CONFIG_PMW3901_MOSI_GPIO` |
| SPI MISO | GPIO 13 | `CONFIG_PMW3901_MISO_GPIO` |
| SPI CS | GPIO 10 | `CONFIG_PMW3901_CS_GPIO` |

镜头朝下，离地 8 cm 以上。SPI 时钟默认 1000000 Hz，
采样率默认 50 Hz。

## 预期行为

烧录后串口先打印 Product ID（应为 0xA3），然后每 200 ms
打印一次，例如：

```text
I (xxx) pmw3901: Flow motion=16 dx=2 dy=-1
```

移动板子时 dx/dy 随之变化；静止时接近 0。

## 构建

```bash
cd examples/esp32s3/pmw3901
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认 Product ID 为 0xA3；移动板子时 dx/dy 响应
方向与移动方向一致。

## 状态

构建 VERIFIED（Round 7）。硬件读数未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
