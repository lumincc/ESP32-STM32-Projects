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

## 预期行为

烧录后串口打印 SCCB 芯片 ID 与
`OV3660 DVP JPEG capture ready`。在 UART 发送
`start` 后，每帧打印 `Frame N: received ... bytes`；
主循环每 1 秒打印帧计数。发送 `stop` 停止采集；
`status` 打印运行状态。帧率目标默认 15 fps，
实际帧率由传感器格式决定。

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

## 状态

构建 VERIFIED（Round 14）。硬件未烧录验证，记
INCONCLUSIVE；OV3660 模组可用性未确认，
传感器 JPEG 格式配置未实现，未运行的验证
明说未运行。
