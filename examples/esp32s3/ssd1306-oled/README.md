# ssd1306-oled — ESP32-S3

## 目的

演示 SSD1306 OLED 显示屏通过 I2C 驱动并绘制图形。

## 原理

本实例直接用 ESP-IDF I2C master API 发送 SSD1306 命令和
数据帧，不依赖 LVGL。`init_display` 按数据手册发送初始化序列
（关屏、时钟、复用比、水平寻址、充电泵、对比度、开屏），
随后维护 128x64 的帧缓冲：`set_pixel` 按页组织像素，
`draw_framebuffer` 用命令 0x21/0x22 设定列与页范围，再以
控制字节 0x40 发送每页 128 字节。循环每 500 ms 刷新一次，
画边框与对角线，并切换中央 16x16 块的显示。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_SSD1306_FREQUENCY_HZ` | 400000 | 范围 10000–400000 |
| `CONFIG_SSD1306_I2C_ADDR` | 60 (0x3C) | 范围 48–63；模块地址 0x3D 时改 61 |
| `CONFIG_SSD1306_WIDTH` / `_HEIGHT` | 128 / 64 | 范围 32–128 / 32–64；`PAGES = HEIGHT / 8` |
| `CONFIG_SSD1306_REFRESH_INTERVAL_MS` | 500 | 范围 100–5000 |
| 超时 | 1000 ms | I2C 发送超时 |
| 控制字节 | 命令 0x00 / 数据 0x40 | `send_cmds` 首字节 0x00 |

### 初始化序列

| 命令 | 用途 |
| --- | --- |
| 0xAE | 显示关 |
| 0xD5 0x80 | 时钟分频 / 振荡器频率 |
| 0xA8 | 复用比（HEIGHT） |
| 0xD3 0x00 | 显示偏移 |
| 0x20 0x00 | 水平寻址模式 |
| 0x8D 0x14 | 充电泵使能 |
| 0xA1 | 段重映射 |
| 0xC8 | 扫描方向反转 |
| 0xA6 | 正常显示 |
| 0x81 0x80 | 对比度 |
| 0xD9 0x21 | 预充电周期 |
| 0xAF | 显示开 |

### 故障排查

- 屏幕全黑：查地址 0x3C/0x3D 与 I2C
  时钟；初始化序列缺失时先查 `init_display`。
- 图案错位：`set_pixel` 按页组织（`y >> 3`），
  宽高改动需同步 `WIDTH`/`HEIGHT`。
- 刷新无变化：每 500 ms 切换中央 16x16
  块；串口打印 `Framebuffer refreshed`。
- 归属说明见 `NOTICE.md`。

### 帧缓冲语义与边界

- `fb` 按 `WIDTH * PAGES`（`PAGES =
  HEIGHT / 8`）组织，`set_pixel` 按 `y >> 3`
  选页、`y & 7` 选位；`x`/`y` 越界时直接
  返回，不报错。`HEIGHT` 不是 8 的倍数时
  `PAGES` 截断，底部像素不显示。
- `draw_framebuffer` 每页先发 0x21/0x22 命令
  （列 0..WIDTH-1，页 page..page+1），再以
  控制字节 0x40 发 `WIDTH + 1` 字节；命令
  失败只 `(void)` 忽略，数据发送用
  `ESP_ERROR_CHECK`。`send_cmds` 本地缓冲
  64 字节，`n + 1 > 64` 时返回
  `ESP_ERR_INVALID_ARG`，初始化序列长度
  20 字节在上限内。
- 每轮 `memset(fb, 0, sizeof(fb))` 后画
  边框与对角线（`y = i * HEIGHT / WIDTH`，
  整数除法），中央 16×16 块（x 32–47、
  y 24–39）在 `blink` 为真时绘制；`blink`
  每轮翻转。`init_display` 的 `0xD5 0x80`
  与 `0xD9 0x21` 值固定，`0xA8` 写入
  `HEIGHT`，改尺寸时初始化随之改变。

### 绘制与启动语义与边界

- `app_main` 先 `i2c_new_master_bus` 与
  `i2c_master_bus_add_device`，打印
  `SSD1306 ready` 后 `init_display`；初始化
  序列用 `static const` 数组一次性发送，
  `ESP_ERROR_CHECK` 失败即中止。
- `set_pixel` 以 `&fb[(y >> 3) * WIDTH +
  x]` 定位字节，再按 `y & 7` 置位或清位；
  越界直接返回。`fb` 为静态数组，
  `WIDTH * PAGES` 字节，每轮 `memset`
  清零后重绘。
- 边框绘制遍历 `x` 与 `y` 两遍，对角线
  用 `i * HEIGHT / WIDTH`（整数除法）；
  中央块 `blink` 为真时画 x 32–47、
  y 24–39 的方块。`send_cmds` 以
  `buf[64]` 发送，首字节 0x00。

### 总线与循环语义与边界

- `app_main` 先建 I2C 总线（`I2C_NUM_0`，
  `glitch_ignore_cnt` 7、内部上拉），
  再以 7 位地址添加设备；两步均用
  `ESP_ERROR_CHECK`。`dev_handle`
  为静态全局变量，`send_cmds` 与
  `draw_framebuffer` 以其发送。
- `send_cmds` 的 `buf[64]` 首字节
  固定 0x00，`n + 1 > 64` 时返回
  `ESP_ERR_INVALID_ARG`；`init_seq`
  共 20 字节，在上限内。`draw_framebuffer`
  的 `buf[WIDTH + 1]` 首字节固定
  0x40，命令发送以 `(void)` 忽略
  结果，数据发送用 `ESP_ERROR_CHECK`。
- 主循环 `blink` 初值 `false`，每轮
  `memset` 后画边框与对角线，
  `blink` 为真时画中央块；打印后
  `blink = !blink`，`vTaskDelay`
  在打印后执行，实际刷新周期
  包含一次 `draw_framebuffer` 耗时。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| SSD1306 VCC | 3.3 V | — |
| SSD1306 GND | GND | — |
| I2C SDA | GPIO 8 | `CONFIG_SSD1306_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_SSD1306_SCL_GPIO` |

I2C 地址默认 0x3C，可用 `CONFIG_SSD1306_I2C_ADDR` 改为
0x3D；频率默认 400000 Hz，尺寸默认 128x64。归属说明见
`NOTICE.md`。

### 引脚冲突提示

默认 SDA/SCL 为 GPIO 8/9；若板上已有 I2C
占用这些引脚，改 `CONFIG_SSD1306_*_GPIO` 后
重新构建。总线内部上拉已启用。

## 预期行为

烧录后屏幕显示边框与对角线，中央方块每 500 ms 开关一次；
串口每 500 ms 打印 `Framebuffer refreshed, block=on/off`。

### 预期输出示例

```text
SSD1306 ready: addr 0x3C, 128x64, 400000 Hz
Framebuffer refreshed, block=off
Framebuffer refreshed, block=on
```

## 构建

```bash
cd examples/esp32s3/ssd1306-oled
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认屏幕图形与串口刷新日志周期一致；若模块地址是
0x3D，先改 `CONFIG_SSD1306_I2C_ADDR` 再烧录。

### 验证要点

- 启动行确认地址与尺寸；每 500 ms
  刷新一次，中央块开关与串口日志
  同步。
- 边框与对角线应完整显示。

## 状态

构建 VERIFIED（Round 6）。屏幕显示未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
