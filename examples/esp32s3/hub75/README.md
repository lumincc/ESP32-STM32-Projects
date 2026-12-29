# hub75 — ESP32-S3

## 目的

演示 HUB75 LED 矩阵驱动：128×64 面板经 LCD_CAM i80
总线与 GDMA 刷新。

## 原理

使用 ESP-IDF 的 `esp_lcd_new_i80_bus`（LCD_CAM i80
底层，含 GDMA）配置 16 条数据线、CLK 与 LAT，并以
10 MHz 像素时钟发送帧缓冲。面板以 1-bit 像素组织；
主循环每 500 ms 绘制一个网格图案。刷新率目标约
488 Hz（64 行 × 每行约 32 us 的扫描周期）。

### 关键参数与调优

- `esp_lcd_i80_bus_config_t`：`dc_gpio_num` 与
  `wr_gpio_num` 均用 CLK（GPIO 8），`data_gpio_nums`
  为 DATA0 起的 16 条连续 GPIO，`bus_width` 16，
  `max_transfer_bytes` 为 128×64，`dma_burst_size` 64。
- `esp_lcd_panel_io_i80_config_t`：`cs_gpio_num` 用
  LAT（GPIO 9），`pclk_hz` 为
  `CONFIG_HUB75_PCLK_HZ`，`trans_queue_depth` 10，
  `lcd_cmd_bits`/`lcd_param_bits` 均为 16，
  `dc_data_level` 1，其余 DC 电平 0。
- 面板句柄用 `esp_lcd_new_panel_ssd1306` 作为通用
  i80 句柄，再 `esp_lcd_panel_reset` / `init` /
  `disp_on_off(true)`；`draw_pattern` 以
  `esp_lcd_panel_draw_bitmap` 整帧发送。
- OE 在启动时拉低；行时序（每行扫描时长）需在
  硬件上调优——PCLK 越高单行越快，但行间
  闪烁与亮度会受 OE 占空比影响。
- `CONFIG_HUB75_REFRESH_MS`（默认 500）是整帧
  重绘间隔，不是行刷新率；降低它会提高图案
  变化频率，不改变 488 Hz 行扫描目标。

### 引脚与时序表

| 信号 | 默认引脚 | 备注 |
| --- | --- | --- |
| CLK | GPIO 8 | 同时作 dc 与 wr |
| LAT | GPIO 9 | 同时作 cs |
| OE | GPIO 10 | 启动拉低 |
| DATA0..15 | GPIO 11–26 | 连续递增，`DATA_PINS` 16 |

| 参数 | 默认 | 范围 |
| --- | --- | --- |
| `CONFIG_HUB75_PCLK_HZ` | 10000000 | 1000000–20000000 |
| `CONFIG_HUB75_REFRESH_MS` | 500 | 100–5000 |

### 故障排查

- 整屏全黑：先查 5 V 独立供电与 GND 共地，再查
  OE 电平与 LAT 时序；串口无 `Frame` 日志时
  先查 i80 初始化错误。
- 只有部分列亮：查 DATA0..15 是否连续、是否
  有虚焊；CLK/LAT 互换会使整帧错位。
- 闪烁或亮度低：降低 `CONFIG_HUB75_PCLK_HZ`
  或调整行扫描时长；OE 占空比过低会直接
  降低亮度。
- 图案错行：确认 `bus_width` 16 与
  `max_transfer_bytes` 128×64，未改动
  `draw_bitmap` 的 128×64 尺寸。

### 图案与句柄语义与边界

- `draw_pattern` 每轮用 `static` 帧缓冲
  重新生成 128×64 网格：`(x + phase) % 16
  == 0 || (y + phase) % 16 == 0` 时置 1；
  `phase` 在 0–3 循环，图案只移动网格线
  位置，不改变像素位深（1 bit）。`fb` 在
  函数内静态，首次进入后保留上一次内容，
  每轮全覆盖。
- `esp_lcd_new_panel_ssd1306` 的
  `panel_config` 只设 `reset_gpio_num = -1`
  与 `bits_per_pixel = 1`，其余默认；面板
  句柄按 SSD1306 驱动创建，只作通用 i80
  句柄使用。`panel_init` 与
  `disp_on_off(true)` 在 `reset` 后执行。
- OE 在 `app_main` 启动时拉低后不再操作；
  无行时序、扫描占空比控制代码。CLK 与
  LAT 分别设为输出方向，但 `dc_gpio_num`
  与 `wr_gpio_num` 共用 CLK，`cs_gpio_num`
  用 LAT。

### 初始化与循环语义与边界

- `app_main` 先把 CLK/LAT/OE 设为输出
  并拉低 OE，再 `esp_lcd_new_i80_bus`、
  `esp_lcd_new_panel_io_i80`、
  `esp_lcd_new_panel_ssd1306`，随后
  `reset`、`init`、`disp_on_off(true)`；
  每一步均用 `ESP_ERROR_CHECK`。
- `data_gpios` 以 `CONFIG_HUB75_DATA0_GPIO
  + i` 生成 16 条连续 GPIO，`data_gpio_nums`
  显式列出 16 个；`max_transfer_bytes`
  为 `WIDTH * 64`（128×64），`dma_burst_size`
  为 64，`bus_width` 为 `DATA_PINS`。
- 主循环 `phase` 初值 0，每轮
  `draw_pattern(phase)` 后打印
  `Frame %d drawn`，`phase` 按
  `(phase + 1) % 4` 循环；`draw_pattern`
  的 `fb` 为 `static`，每轮全覆盖。

### 配置与句柄语义与边界

- `bus_config` 的 `clk_src` 为
  `LCD_CLK_SRC_DEFAULT`，`dc_gpio_num`
  与 `wr_gpio_num` 共用 CLK，
  `data_gpio_nums` 显式列出 16 个
  GPIO，`bus_width` 为 `DATA_PINS`，
  `max_transfer_bytes` 为 `WIDTH * 64`，
  `dma_burst_size` 为 64。`io_config`
  的 `trans_queue_depth` 为 10，
  `dc_idle_level`/`dc_cmd_level`/
  `dc_dummy_level` 均为 0、
  `dc_data_level` 为 1。
- `panel_config` 只设
  `reset_gpio_num = -1` 与
  `bits_per_pixel = 1`；`panel` 为
  静态全局句柄，`draw_pattern` 以
  `esp_lcd_panel_draw_bitmap(panel, 0, 0,
  WIDTH, HEIGHT, fb)` 整帧发送。
  `fb` 为 `static uint8_t[WIDTH * HEIGHT]`，
  每轮全覆盖；`phase` 初值 0，
  按 `(phase + 1) % 4` 循环。
- `app_main` 的 `data_gpios` 数组
  先以 `CONFIG_HUB75_DATA0_GPIO + i`
  生成，再写入 `bus_config`；
  `gpio_set_direction` 与
  `gpio_set_level` 均用 `ESP_ERROR_CHECK`，
  OE 在启动时拉低后不再操作。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| HUB75 VCC | 5 V 独立供电 | — |
| HUB75 GND | GND | — |
| CLK | GPIO 8 | `CONFIG_HUB75_CLK_GPIO` |
| LAT | GPIO 9 | `CONFIG_HUB75_LAT_GPIO` |
| OE | GPIO 10 | `CONFIG_HUB75_OE_GPIO` |
| DATA0 | GPIO 11 | `CONFIG_HUB75_DATA0_GPIO`（DATA1..15 依次 +1） |

像素时钟默认 10000000 Hz，刷新间隔默认 500 ms。
面板必须 5 V 独立供电，ESP32-S3 只提供逻辑信号；
DATA0..15 必须连续递增，断线一根会使对应列
整体异常。

### 接线要点

- 5 V 独立供电与逻辑共地；ESP32-S3 只
  提供 CLK/LAT/OE 与数据线。
- DATA0..15 连续递增（GPIO 11–26）；断
  线一根使对应列整体异常。

## 预期行为

烧录后矩阵显示网格图案并每 500 ms 变化一次相位；
串口打印 `Frame N drawn`。

### 预期输出示例

```text
HUB75 128x64: CLK GPIO 8, LAT GPIO 9, OE GPIO 10, DATA0 GPIO 11, 10000000 Hz (target ~488 Hz refresh)
Frame 0 drawn
Frame 1 drawn
```

## 构建

```bash
cd examples/esp32s3/hub75
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认矩阵亮点与串口帧日志一致；测刷新率
时观察闪烁。行时序调优需在硬件上完成，
未验证前不升级硬件状态。

### 验证要点

- 启动行确认引脚与 PCLK；每 500 ms
  一帧，phase 在 0–3 循环。
- 亮点与串口 `Frame N drawn` 同步；
  行时序调优需在硬件上完成。

## 状态

构建 VERIFIED（Round 11；Round 14 仅深化文档）。
硬件显示未烧录验证，记 INCONCLUSIVE，
未运行的验证明说未运行。
