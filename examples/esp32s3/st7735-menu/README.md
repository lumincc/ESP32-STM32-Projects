# st7735-menu — ESP32-S3

## 目的

演示 ST7735 SPI 128×128 显示屏的双页菜单：按钮切换双页，
开关切换深/浅模式。

## 原理

裸 SPI 驱动（不依赖 LVGL）：DC 引脚区分命令与数据，
SPI2 以 10 MHz 发送 ST7735 命令（睡眠关闭、RGB565、
窗口 0x2A/0x2B、电源寄存器、显示开启）和像素数据
（0x2D）。`draw_page` 以全屏填充 + 边框表示当前页
与模式。GPIO 1 按钮按下切换页，GPIO 2 开关电平切换
深/浅模式。

### 关键参数与调优

- 初始化：RST 拉低 10 ms 后抬高，再等待 10 ms；
  随后写 0x3A（RGB565，值 0x05）、0x2A/0x2B
  窗口（0..127）、电源寄存器 0xC0–0xC5
  （0x00/0xC0/0x15/0x00/0x00/0x00），
  再发 0x11 睡眠关闭与 0x28 显示开启。
- `set_window` 用 0x2E（列）与 0x2F（行）设定
  窗口，`draw_fill`/`draw_border` 以 0x2D
  逐行写 RGB565 像素（每行 128×2 字节）。
- 按钮与开关均为上拉输入；主循环以 50 ms
  轮询，按钮从高变低切换页，开关电平变化
  切换深/浅（`dark = !sw`）。
- `CONFIG_ST7735_CLOCK_HZ`（默认 10000000）
  决定 SPI 时序；过高会使部分模块错位，
  先降到 5 MHz 排除时序问题。
- 本实例不实现文字绘制，页面只以填充与
  边框区分；深色为黑底白框，浅色为
  白底黑框。

### 命令表

| 命令 | 用途 |
| --- | --- |
| 0x3A | RGB565 格式（值 0x05） |
| 0x2A / 0x2B | 初始化窗口（列 / 行 0..127） |
| 0xC0–0xC5 | 电源寄存器 |
| 0x11 / 0x28 | 睡眠关闭 / 显示开启 |
| 0x2E / 0x2F | `set_window` 的列 / 行窗口 |
| 0x2D | 像素数据（RGB565） |

| 参数 | 默认 | 范围 |
| --- | --- | --- |
| `CONFIG_ST7735_CLOCK_HZ` | 10000000 | 100000–20000000 |
| 轮询间隔 | 50 ms | 固定 |
| 尺寸 | 128×128 | 固定 |

### 故障排查

- 屏幕全黑：查 RST 脉冲与 0x11/0x28 是否发送；
  先降 SPI 时钟到 5 MHz 排除时序问题。
- 图案错位：查 DC 引脚区分命令/数据与
  CS 接线；DC 固定会使命令被当数据。
- 按钮无反应：确认按钮为上拉输入且按下
  时电平由高变低；50 ms 轮询下短按
  可能漏检。
- 模式不切换：确认开关电平变化被检测；
  `dark = !sw`，开关接线反接时
  深/浅与电平相反。

### 绘图与按键语义与边界

- `draw_fill` 先 `set_window(0, 0, WIDTH-1,
  HEIGHT-1)` 并发 0x2D，再逐行发送
  `WIDTH * 2` 字节的 `static` 缓冲；行数
  固定 128，`buf` 在函数内静态，每轮
  重新填充。`draw_border` 只写首行与末行
  （窗口高 1 行），左右边界不绘制。
- `send_cmd` 先拉低 DC 再发 8 位命令，
  `send_data` 先拉高 DC 再发 `len * 8` 位；
  `send_cmd_data` 依次发送命令与数据。
  `set_window` 用 0x2E（列）与 0x2F（行）
  各发 4 字节大端坐标。初始化的
  `sleep_off` 数组只声明并 `(void)`，
  实际发 0x11 与 0x28。
- 按钮检测只在 `!button && last_button`
  时切换页（上升沿触发）；开关在
  `sw != last_switch` 时切换 `dark = !sw`。
  `last_button`/`last_switch` 初值均为
  `true`，上拉输入下初始按下不触发。
  轮询固定 50 ms，短于 50 ms 的按键可能
  漏检；`page` 在 0–1 循环。

### 初始化与循环语义与边界

- `app_main` 先 `spi_bus_initialize` 与
  `spi_bus_add_device`（`queue_size` 1、
  `max_transfer_sz` `WIDTH * 2`），再设
  DC/RST 为输出、按钮/开关为输入加
  `GPIO_PULLUP_ONLY`，随后 `init_display`
  并画第一页（`page` 0、`dark` false）。
- `init_display` 的 RST 脉冲为低 10 ms、
  抬高后等 10 ms；命令顺序为 0x3A、
  0x2A、0x2B、0xC0–0xC5、0x11、0x28。
  `send_cmd`/`send_data` 每次先改 DC
  电平再发送，`send_cmd_data` 依次
  发送命令与数据。
- 主循环 `last_button`/`last_switch`
  初值均为 `true`；按钮在 `!button &&
  last_button` 时切换页，开关在
  `sw != last_switch` 时切换 `dark =
  !sw`；`draw_page` 先 `draw_fill(bg)`
  再 `draw_border(fg)`，打印
  `Page %d (%s mode)`。

### 总线与绘制语义与边界

- `bus_cfg` 的 `miso_io_num` 为 -1、
  `quadwp_io_num` 与 `quadhd_io_num`
  均为 -1、`max_transfer_bytes` 为
  `WIDTH * 2`；`dev_cfg` 的 `mode`
  为 0、时钟源为默认、`queue_size`
  为 1。`dev_handle` 为静态全局
  变量，`send_cmd`/`send_data` 以其
  发送，`send_data` 的 `length` 为
  `len * 8`。
- `draw_fill` 的 `buf[WIDTH * 2]` 为
  `static`，按大端写入 `color`；
  `draw_border` 复用同一 `buf`，
  先写首行再写末行。`set_window`
  的 `d[4]` 以大端写 `x0`/`x1`
  与 `y0`/`y1`，`send_cmd_data`
  依次发送命令与数据。
- 主循环 `button` 与 `sw` 均以
  `gpio_get_level(...) == 1` 取电平；
  `last_button`/`last_switch` 初值
  `true`，`vTaskDelay` 固定 50 ms。
  `page` 按 `(page + 1) % 2` 循环，
  `dark` 以 `!sw` 赋值。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| ST7735 VCC | 3.3 V | — |
| ST7735 GND | GND | — |
| SPI SCK | GPIO 12 | `CONFIG_ST7735_SCK_GPIO` |
| SPI MOSI | GPIO 11 | `CONFIG_ST7735_MOSI_GPIO` |
| SPI CS | GPIO 10 | `CONFIG_ST7735_CS_GPIO` |
| LCD DC | GPIO 8 | `CONFIG_ST7735_DC_GPIO` |
| LCD RST | GPIO 9 | `CONFIG_ST7735_RST_GPIO` |
| 按钮 | GPIO 1 | `CONFIG_ST7735_BUTTON_GPIO` |
| 开关 | GPIO 2 | `CONFIG_ST7735_SWITCH_GPIO` |

SPI 时钟默认 10000000 Hz。按钮与开关默认上拉。

### 接线要点

- MISO 未使用（`miso_io_num = -1`）；只写
  命令与数据。
- DC 区分命令（低）与数据（高）；固定
  DC 会使命令被当数据。

## 预期行为

烧录后屏幕显示第一页（浅色）；按按钮切换到第二页；
拨动开关切换深色模式。串口打印 `Page N (light/dark mode)`。

### 预期输出示例

```text
Page 0 (light mode)
Page 1 (light mode)
Page 1 (dark mode)
```

## 构建

```bash
cd examples/esp32s3/st7735-menu
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认屏幕填充与边框、按钮切换页、开关切换模式。

### 验证要点

- 启动先画第一页（浅色）；按钮按下
  切换页，开关拨动切换深/浅。
- 串口每切换打印 `Page N (light/dark mode)`。

## 状态

构建 VERIFIED（Round 10；Round 14 仅深化文档）。
硬件显示未烧录验证，记 INCONCLUSIVE，
未运行的验证明说未运行。
