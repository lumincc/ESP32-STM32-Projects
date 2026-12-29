# uprint

## 目的

3D 打印机打印服务器（Basic 变体，≥4 MB Flash）：从
microSD 读取 G-code 文件，经 USB Host CDC 接口以
串流方式发送给打印机，支持开始、暂停、恢复、取消
与 M73 进度报告。

## 原理

- microSD 以 SDMMC 4 位总线（默认 20 MHz）挂载为
  FAT 文件系统 `/sdcard`；`list` 列出文件，
  `start` 先数一遍总行数再开打印任务。
- USB Host 只安装在根端口（`peripheral_map = BIT(0)`），
  不支持 Hub；枚举后遍历配置描述符，寻找 CDC 数据
  接口（类 0x02 或 0x10）下同时有 bulk IN 与 bulk OUT
  端点，认领后各分配一个 64 字节传输。
- 打印任务逐行读文件，跳过注释与空行，每行经
  bulk OUT 发送并等 bulk IN 收到含 `ok` 的响应
  （超时 `UPRINT_ACK_TIMEOUT_MS`）；每行确认后
  计数，进度百分比每达到 `UPRINT_M73_INTERVAL`
  （默认 5%）发送一次 `M73 P<n>`。
- `pause` 置暂停标志，任务在行边界停住；
  `resume` 继续；`cancel` 置取消标志，任务在
  下一行边界退出；`status` 打印附加状态与进度。
  打印机断开时打印状态复位。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| USB Host D+/D- | GPIO 19 / GPIO 20 | ESP32-S3 原生 USB 口，接打印机 USB 口 |
| SD CLK / CMD | GPIO 38 / GPIO 39 | `UPRINT_SD_CLK_GPIO` / `UPRINT_SD_CMD_GPIO` |
| SD D0–D3 | GPIO 40 / 41 / 42 / 2 | `UPRINT_SD_D0_GPIO` … `UPRINT_SD_D3_GPIO` |
| 控制台 | GPIO 19 / GPIO 20 | ESP32-S3 原生 USB 口（USB-Serial-JTAG） |

SD 卡需预格式化为 FAT。打印机须暴露标准 CDC
数据接口（USB 串口模式）。

## 预期行为

- 启动打印 `SD mounted`（或挂载失败警告）与
  `uprint ready`；插入打印机后打印
  `printer attached: iface ...`。
- `list` 列出 SD 根目录文件；`start file.gcode`
  后逐行发送并等待 `ok`，`status` 显示进度；
  `pause`/`resume`/`cancel` 按预期控制。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/uprint
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

插入 SD 卡与打印机，输入 `list`、`start <文件>`，
观察 `status` 进度与打印机动作。硬件未在自动化
会话中烧录与观察，行为状态为 `INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建
  0 个 `warning:`，`uprint.bin` 0x58510 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 限制：Basic 变体；单打印机、单文件串行；不做
  CDC 控制行（串口参数协商）、不做断线续传与
  掉电恢复；M73 仅本地计数，不向打印机回读状态。
