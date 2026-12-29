# ov3660-camera — ESP32-S3

## 目的

演示 OV3660 相机经 DVP 接口采集 JPEG 帧，并通过
UART 控制采集与帧率目标。

## 原理

本实例用 `esp_cam_new_dvp_ctlr` 配置 8 位 DVP
（`pic_format_jpeg` 标志，忽略颜色类型），
`esp_cam_ctlr_alloc_buffer` 分配 640×480 帧缓冲，
`esp_cam_ctlr_enable` 后由 UART 任务
`start`/`stop` 控制 `esp_cam_ctlr_start`/
`esp_cam_ctlr_stop`。`on_get_new_trans` 把缓冲
交给驱动，`on_trans_finished` 计数并打印
`received_size`。UART 命令还支持 `fps N`
（1–30，记录目标值）和 `status`。`probe_sensor`
用 I2C（SCCB，100000 Hz，地址 0x3C）读
寄存器 0x3000（期望 0x36）与 0x300A（期望
0x60）确认 OV3660。XCLK 默认 20000000 Hz。
独立实现重写，参考 `Badhusha8/ov3660_stream`
（无 LICENSE）结构但不复制代码；ESP-IDF 5.5
没有内置 OV3660 传感器驱动，故 JPEG 格式寄存器
表未写入，实际帧流依赖传感器已预配置为
JPEG/DVP；`fps` 命令只记录目标，不重新配置
传感器。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_OV3660_HRES` / `_VRES` | 640 / 480 | 帧缓冲 `FRAME_BUF_MAX` 固定 640×480；改分辨率需同步改缓冲上限 |
| `CONFIG_OV3660_UART_BAUD` | 115200 | UART1 控制口；范围 9600–115200 |
| `CONFIG_OV3660_REPORT_INTERVAL_MS` | 1000 | 主循环帧计数打印间隔；范围 100–10000 |
| XCLK | 20000000 Hz | DVP 配置固定 |
| `dma_burst_size` | 64 | DVP DMA 配置 |
| SCCB | 100000 Hz, 地址 0x3C | 探查芯片 ID |

### UART 命令表

| 命令 | 效果 |
| --- | --- |
| `start` | `esp_cam_ctlr_start`，开始采集 |
| `stop` | `esp_cam_ctlr_stop`，停止采集 |
| `fps N`（1–30） | 只记录目标帧率；传感器格式未重新配置 |
| `status` | 打印 running / frames / target_fps |

命令以 `strncmp` 匹配前几字符；每条命令回显
到 UART。默认目标帧率 15 fps，实际帧率由
传感器格式决定。

### 故障排查

- 无帧：检查 DVP 引脚与传感器是否已配置为
  JPEG 输出；JPEG 格式寄存器表未写入，
  依赖传感器预配置。
- SCCB ID 不符：打印 `Unexpected chip ID`；
  确认地址 0x3C 与 SDA/SCL 引脚。
- 帧缓冲分配失败：`esp_cam_ctlr_alloc_buffer`
  失败时打印 `Frame buffer allocation failed` 并退出。
- `fps` 无效：只记录目标值，不重新配置
  传感器；不要期待实际帧率变化。

### 采集语义与边界

- `on_get_new_trans` 只在 `running` 为真
  时把单缓冲交给驱动；`bk_buffer_dis = 1`
  表示无后备缓冲。
- `FRAME_BUF_MAX` 固定 640×480；改
  `CONFIG_OV3660_HRES`/`_VRES` 时需
  同步改缓冲上限，否则大分辨率帧
  会被截断。
- `pic_format_jpeg` 与颜色类型
  `CAM_CTLR_COLOR_RGB565` 冲突时以
  JPEG 为准；JPEG 格式寄存器表未
  写入，依赖传感器预配置。
- `on_trans_finished` 只计数并打印
  `received_size`；帧内容不保存。

### 控制语义与边界

- `uart_task` 用 `uart_driver_install`
  的接收缓冲 1024（发送缓冲与队列为 0），
  每轮 `uart_read_bytes` 取最多 15 字节
  （`sizeof(cmd) - 1`，超时 100 ms）；
  命令以 `strncmp` 前几字符匹配，
  `fps` 用 `atoi(cmd + 3)` 解析。未知命令
  不处理，但回显仍发送。
- `on_get_new_trans` 在 `running` 为假时
  返回 `false`，不把缓冲交给驱动；返回
  值恒为 `false`，不代表成功。`probe_sensor`
  的 I2C 总线与设备句柄在函数内创建，
  探查失败只打印警告，不退出；`sccb_read16`
  以 2 字节大端寄存器地址发送。
- `esp_cam_ctlr_enable` 后 `uart_task` 与
  主循环并行运行：主循环只打印计数，
  `frame_count`/`running`/`target_fps`
  均为 `volatile int`；`target_fps`
  初值 15，`fps` 命令只改此记录值。
  `frame_buf_len` 固定为
  `FRAME_BUF_MAX`（640×480）。

### 缓冲与配置语义与边界

- `app_main` 先把 `running` 置 0、
  `target_fps` 置 15，再 `probe_sensor`；
  探查只读 0x3000 与 0x300A 两字节，
  读到即打印 `0x%02X%02X`，ID 不符
  只打印警告，不阻止后续 DVP 配置。
- `esp_cam_ctlr_alloc_buffer` 以
  `MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA`
  分配 `FRAME_BUF_MAX` 字节；分配
  失败打印 `Frame buffer allocation failed`
  并直接返回，不执行 enable。
- DVP 配置 `ctlr_id` 为 0、
  `clk_src` 为默认、`cam_data_width`
  为 8、`dma_burst_size` 为 64、
  `xclk_freq` 为 20000000；`pin_cfg`
  的 `data_io` 按 D0 到 D7 配置顺序
  排列。两个事件回调均返回 `false`；
  `on_trans_finished` 每次计数一次
  并打印 `received_size`。
- `uart_task` 以栈 4096、优先级 5
  在 `esp_cam_ctlr_enable` 后创建，
  与主循环的计数打印并行运行。

### 帧处理与状态语义与边界

- `on_get_new_trans` 在 `running`
  为假时返回 `false`；为真时把
  `frame_buffer` 与 `frame_buf_len`
  填入 `*trans`，仍返回 `false`。
  `on_trans_finished` 以
  `frame_count++` 计数并打印
  `trans->received_size`，返回
  `false`。两个回调均忽略
  `handle` 与 `arg`。
- `uart_task` 的 `config` 用
  `UART_DATA_8_BITS`、`UART_PARITY_DISABLE`、
  `UART_STOP_BITS_1`、`UART_HW_FLOWCTRL_DISABLE`、
  `UART_SCLK_DEFAULT`；`uart_driver_install`
  的接收缓冲为 1024，发送缓冲与
  队列为 0。`cmd[16]` 预置零值，
  `uart_read_bytes` 取 `sizeof(cmd) - 1`
  字节，超时 100 ms。
- `probe_sensor` 的 `bus_handle`
  与 `dev_handle` 在函数内声明；
  读失败时 `r1`/`r2` 以 `(int)` 打印。
  `sccb_read16` 的 `addr[2]` 以
  大端写寄存器地址。`frame_count`、
  `running` 与 `target_fps` 均为
  `volatile int`。

## 接线
| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| SCCB SDA | GPIO 4 | `CONFIG_OV3660_SCCB_SDA_GPIO` |
| SCCB SCL | GPIO 5 | `CONFIG_OV3660_SCCB_SCL_GPIO` |
| D0 | GPIO 11 | `CONFIG_OV3660_D0_GPIO` |
| D1 | GPIO 9 | `CONFIG_OV3660_D1_GPIO` |
| D2 | GPIO 8 | `CONFIG_OV3660_D2_GPIO` |
| D3 | GPIO 10 | `CONFIG_OV3660_D3_GPIO` |
| D4 | GPIO 12 | `CONFIG_OV3660_D4_GPIO` |
| D5 | GPIO 18 | `CONFIG_OV3660_D5_GPIO` |
| D6 | GPIO 17 | `CONFIG_OV3660_D6_GPIO` |
| D7 | GPIO 16 | `CONFIG_OV3660_D7_GPIO` |
| PCLK | GPIO 13 | `CONFIG_OV3660_PCLK_GPIO` |
| DE | GPIO 7 | `CONFIG_OV3660_DE_GPIO` |
| VSYNC | GPIO 6 | `CONFIG_OV3660_VSYNC_GPIO` |
| XCLK | GPIO 15 | `CONFIG_OV3660_XCLK_GPIO` |
| UART TX | GPIO 21 | `CONFIG_OV3660_UART_TX_GPIO` |
| UART RX | GPIO 20 | `CONFIG_OV3660_UART_RX_GPIO` |
| VCC | 3.3 V | — |
| GND | GND | — |

分辨率默认 640×480，可用
`CONFIG_OV3660_HRES` / `CONFIG_OV3660_VRES` 调整；
UART 默认端口 1、115200 波特率。OV3660 模组
可用性未确认。

### 引脚冲突提示

DVP 8 位数据线与 PCLK/DE/VSYNC/XCLK 共 12
个引脚；若板上已有占用，改 `CONFIG_OV3660_*_GPIO`
后重新构建。SCCB 与 DVP 共用同一模组供电。

## 预期行为

烧录后串口打印 SCCB 芯片 ID 与
`OV3660 DVP JPEG capture ready`。在 UART 发送
`start` 后，每帧打印 `Frame N: received ... bytes`；
主循环每 1 秒打印帧计数。发送 `stop` 停止采集；
`status` 打印运行状态。帧率目标默认 15 fps，
实际帧率由传感器格式决定。

### 预期输出示例

```text
SCCB chip ID hi 0x36 lo 0x60 => 0x3660
OV3660 identified
OV3660 DVP JPEG capture ready: 640x480, XCLK 20 MHz, SCCB GPIO 4/5. Send 'start' on UART.
Frame 1: received 24576 bytes
Frames=1, running=1, target_fps=15
```

## 构建

```bash
cd examples/esp32s3/ov3660-camera
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认 SCCB ID 为 0x36/0x60、发送 `start`
后帧计数增长；若无帧，检查 DVP 引脚与传感器
是否已配置为 JPEG 输出。

### 验证要点

- 启动先做 SCCB 探查；ID 为 0x3660 才
  打印 `OV3660 identified`。
- 发送 `start` 后每帧打印 `received_size`；
  `stop` 后计数停止。
- `fps` 只记录目标；实际帧率由传感器
  预配置决定。

## 状态

构建 VERIFIED（Round 14）。硬件未烧录验证，记
INCONCLUSIVE；OV3660 模组可用性未确认，
传感器 JPEG 格式配置未实现，未运行的验证
明说未运行。
