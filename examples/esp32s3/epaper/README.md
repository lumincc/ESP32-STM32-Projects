# epaper — ESP32-S3

## 目的

演示 Waveshare SSD1680 墨水屏（2.13" V4，250x122）
通过裸 SPI 驱动并刷新黑/红双色图案。

## 原理

本实例不依赖 LVGL 或 ESP-IDF 内置 panel 驱动
（ESP-IDF 5.5 没有 SSD1680 驱动），直接用
`spi_bus_initialize` / `spi_bus_add_device` 配置 SPI2
并以 `spi_device_polling_transmit` 发送命令与数据；
`send_cmd` 把 DC 拉低、`send_data` 把 DC 拉高。
`epaper_reset` 拉低 RST 100 ms 后抬高并等待 BUSY
变高；`epaper_init` 发送无数据命令 0x28 与 0x2F。
`epaper_refresh` 按行字节组织 250x122 帧缓冲
（每行 32 字节），发送 0x24 后写黑帧、0x26 后写红
帧、0x22 后发送 0xFF 触发刷新，再等待 BUSY 变高。
黑帧为 16 像素方格棋盘，红帧为 8 像素竖条；
每 `CONFIG_EPAPER_REFRESH_MS`（默认 5000 ms）
刷新一次。独立实现重写，参考 MIT 的
`suleymangunel/ePaperV2` 结构。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_EPAPER_SPI_CLOCK_HZ` | 1000000 | SPI2 模式 0 时钟；范围 100000–2000000 |
| `CONFIG_EPAPER_WIDTH` / `_HEIGHT` | 250 / 122 | 帧缓冲尺寸；`ROW_BYTES = (WIDTH + 7) / 8`，`FRAME_BYTES = ROW_BYTES × HEIGHT`（3904 字节/平面） |
| `CONFIG_EPAPER_REFRESH_MS` | 5000 | 刷新间隔；范围 1000–60000 |
| 复位脉冲 | 100 ms 低 / 100 ms 等待 | `epaper_reset` 固定时序，之后等 BUSY 高（超时 2000 ms） |
| 刷新等待 | BUSY 高，超时 5000 ms | `wait_busy` 每 10 ms 轮询一次 |

### 命令序列

| 命令 | 用途 |
| --- | --- |
| 0x28 | 初始化（无数据） |
| 0x2F | 初始化（无数据） |
| 0x24 | 写黑帧数据 |
| 0x26 | 写红帧数据 |
| 0x22 | 刷新触发，随后发送 0xFF 数据字节 |

`send_cmd` 先把 DC 拉低，`send_data` 先把 DC
拉高；命令与数据不可混淆。黑帧为 16 像素方格
棋盘 `((x/16 + y/16) % 2 == 0)`，红帧为 8 像素
竖条 `(x % 32) < 8`，像素按 `1 << (x & 7)` 置位。

### 故障排查

- 屏无刷新：检查 BUSY 超时日志；BUSY 未变高
  时先查 BUSY 接线、电源与复位脉冲。
- 图案错位：确认 `CONFIG_EPAPER_WIDTH` /
  `CONFIG_EPAPER_HEIGHT` 与模组规格一致；
  1.54" V2 需改宽高，命令序列不变。
- 刷新间隔太短：墨水屏刷新本身缓慢，条纹
  变化以数秒计；`CONFIG_EPAPER_REFRESH_MS`
  最小 1000 ms。
- DC 拉错：`send_cmd` 必须 DC 低、`send_data`
  必须 DC 高；混淆时屏不响应。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| DC | GPIO 8 | `CONFIG_EPAPER_DC_GPIO` |
| RST | GPIO 9 | `CONFIG_EPAPER_RST_GPIO` |
| CS | GPIO 10 | `CONFIG_EPAPER_CS_GPIO` |
| MOSI | GPIO 11 | `CONFIG_EPAPER_MOSI_GPIO` |
| SCLK | GPIO 12 | `CONFIG_EPAPER_SCLK_GPIO` |
| BUSY | GPIO 13 | `CONFIG_EPAPER_BUSY_GPIO` |
| VCC | 3.3 V | — |
| GND | GND | — |

器件为 Waveshare 2.13" V4 SSD1680（250x122）；
若用 1.54" V2，需改 `CONFIG_EPAPER_WIDTH` /
`CONFIG_EPAPER_HEIGHT`，命令序列保持不变。
SPI 频率默认 1000000 Hz，可用
`CONFIG_EPAPER_SPI_CLOCK_HZ` 调整。

### 接线要点

- MISO 未使用（`miso_io_num = -1`）；只写
  命令与数据，不读回数据。
- BUSY 为输入引脚；复位与刷新均等待它变高，
  接线错误会表现为超时警告。

## 预期行为

烧录后墨水屏先复位，随后每 5 秒刷新一次：
黑色棋盘格与红色竖条交替可见；串口打印
`EPAPER refresh done, BUSY high`。墨水屏刷新
本身缓慢，条纹变化以数秒计。

### 预期输出示例

```text
EPAPER SSD1680 250x122: DC GPIO 8, RST GPIO 9, CS GPIO 10, MOSI GPIO 11, SCLK GPIO 12, BUSY GPIO 13, 1000000 Hz, 3904 bytes/plane
EPAPER refresh done, BUSY high
```

## 构建

```bash
cd examples/esp32s3/epaper
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认屏上棋盘与竖条图案与串口刷新日志
周期一致；BUSY 超时警告则检查 BUSY 接线与
电源。模组可用性未确认，硬件状态记 INCONCLUSIVE。

### 验证要点

- 复位后等待 BUSY 高；超时则查 BUSY 与
  电源。
- 每 5 秒一次刷新，串口应打印
  `EPAPER refresh done, BUSY high`；屏上
  棋盘与竖条与日志周期一致。
- 刷新缓慢属墨水屏固有特性，不代表故障。

## 状态

构建 VERIFIED（Round 12）。硬件未烧录验证，记
INCONCLUSIVE；Waveshare 模组可用性未确认，
未运行的验证明说未运行。
