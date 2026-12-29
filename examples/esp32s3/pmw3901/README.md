# pmw3901 — ESP32-S3

## 目的

演示 PMW3901 光流传感器经 SPI2 读取运动增量。

## 原理

PMW3901 用 SPI 寄存器：0x0D 为 Product ID（应为 0xA3），
0x02 为 Motion，0x04/0x05 为 Delta X 低/高字节，0x06/0x07
为 Delta Y 低/高字节。`read_reg` 以地址 | 0x80 发送读命令，
再发一个字节取回数据；Delta 按有符号 16 位拼接。主循环
以 50 Hz 读一帧运动与增量，每 200 ms 打印一次。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_PMW3901_CLOCK_HZ` | 1000000 | SPI2 模式 0 时钟；范围 100000–1000000 |
| `CONFIG_PMW3901_SAMPLE_HZ` | 50 | 采样率；范围 10–50；打印间隔固定 200 ms |
| `max_transfer_sz` | 16 | 每帧 2 字节传输（命令 + 数据） |

### 寄存器表

| 寄存器 | 用途 |
| --- | --- |
| 0x0D | Product ID（期望 0xA3） |
| 0x02 | Motion（运动标志） |
| 0x04 / 0x05 | Delta X 低 / 高字节 |
| 0x06 / 0x07 | Delta Y 低 / 高字节 |

读命令 = 寄存器地址 | 0x80，再发一个 dummy
字节取回数据；Delta 按有符号 16 位拼接
（`high << 8 | low`）。启动先读 Product ID
并与 0xA3 比对，不符时打印警告。

### 故障排查

- Product ID 不是 0xA3：打印
  `Unexpected product ID; sensor may not be wired`；
  先查 CS/MOSI/MISO 接线与 SPI 时钟。
- 读失败打印 `PMW3901 read failed`：逐寄存器
  排查；单次失败后继续循环。
- dx/dy 恒为 0：镜头离地不足 8 cm 或表面
  无纹理；移动板子时应随之变化。
- 方向反了：Delta 符号由高低字节拼接决定；
  与移动方向核对后再判断接线。

### 采样语义与边界

- 每轮读 5 个寄存器（Motion、Delta
  X/Y 高低字节）；任一读失败打印
  `PMW3901 read failed` 并跳过该轮。
- Delta 按有符号 16 位拼接
  （`high << 8 | low`）；负值表示
  反方向移动。
- 采样率默认 50 Hz，打印间隔固定
  200 ms；采样率低于 10 Hz 时
  Kconfig 不允许。
- Product ID 只在启动读一次；不
  符时打印警告后仍继续采样。

### 传输语义与边界

- `read_reg` 发送 2 字节 `{reg | 0x80,
  0x00}`，`length` 与 `rxlength` 均为
  16 位，取 `rx[1]`；`ret != ESP_OK` 时
  `*value` 不更新。`max_transfer_sz`
  为 16，`queue_size` 为 1。
- `combine` 以 `int16_t` 把高字节与
  低字节拼接；`motion` 只打印、不做
  运动位判断。主循环任一寄存器读失败
  即 `continue`，`elapsed_ms` 不累加；
  打印用 `elapsed_ms` 累加 `delay_ms`，
  `delay_ms` 为 `1000 / SAMPLE_HZ` 的
  整数除法（50 Hz 时 20 ms）。
- Product ID 只在启动读一次且用
  `ESP_ERROR_CHECK`；不符时打印警告
  后继续；采样率 `CONFIG_PMW3901_SAMPLE_HZ`
  的 Kconfig 上限为 50。

### 启动与循环语义与边界

- `app_main` 以 `SPI2_HOST` 建总线，
  `quadwp_io_num` 与 `quadhd_io_num`
  为 -1、`max_transfer_sz` 为 16、
  DMA 为自动；设备用模式 0、
  默认时钟源、队列 1。Product ID
  读失败用 `ESP_ERROR_CHECK` 中止，
  ID 不符只警告后继续采样。
- `read_reg` 的 `rx` 预置零值，
  第二字节发送 0 作为 dummy；
  读失败时 `*value` 保持原值。
- 主循环 `delay_ms` 与 `print_ms`
  （200）为整数；打印条件在
  累加 `delay_ms` 之前判断
  `elapsed_ms >= print_ms`，打印后
  才把 `elapsed_ms` 复位为 0。
  读失败分支 `vTaskDelay` 后
  `continue`，`elapsed_ms` 不累加，
  因此失败轮次不计入打印节拍。

### 传输与配置语义与边界

- `bus_config` 的 `quadwp_io_num`
  与 `quadhd_io_num` 为 -1、
  `max_transfer_sz` 为 16；`dev_config`
  的 `mode` 为 0、`clock_source` 为
  默认、`queue_size` 为 1。`dev_handle`
  为静态全局变量。`id` 预置零值，
  读失败用 `ESP_ERROR_CHECK` 中止。
- `read_reg` 的 `tx[2]` 为
  `{reg | 0x80, 0x00}`、`rx[2]` 预置
  零值；`length` 与 `rxlength` 均为
  16，`ret == ESP_OK` 时取 `rx[1]`。
  `combine` 以 `(int16_t)((uint16_t)high
  << 8 | low)` 组装有符号 16 位。
- 主循环的 `motion`、`xl`、`xh`、
  `yl`、`yh` 未初始化读后使用；
  任一读失败打印 `PMW3901 read failed`
  后 `vTaskDelay` 并 `continue`。
  `delay_ms` 以 `1000 / CONFIG_PMW3901_SAMPLE_HZ`
  整数除法计算，`print_ms` 固定 200。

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

### 接线要点

- SPI2 模式 0；CS 单独拉低。镜头朝下、
  离地 8 cm 以上，地面应有纹理。
- 引脚默认 10–13；若板上已有 SPI 占用，
  改 `CONFIG_PMW3901_*_GPIO` 后重新构建。

## 预期行为

烧录后串口先打印 Product ID（应为 0xA3），然后每 200 ms
打印一次，例如：

```text
I (xxx) pmw3901: Flow motion=16 dx=2 dy=-1
```

移动板子时 dx/dy 随之变化；静止时接近 0。

### 预期输出示例

```text
PMW3901 product ID 0xA3 (expect 0xA3), SCK GPIO 12, MOSI 11, MISO 13, CS 10, 1000000 Hz
Flow motion=16 dx=2 dy=-1
Flow motion=0 dx=0 dy=0
```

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

### 验证要点

- 启动行确认 Product ID 为 0xA3。
- 移动时 dx/dy 随之变化；静止接近 0。
- 每 200 ms 打印一次，采样率默认 50 Hz。

## 状态

构建 VERIFIED（Round 7）。硬件读数未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
