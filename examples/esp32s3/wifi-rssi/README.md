# wifi-rssi — ESP32-S3

## 目的

演示 APSTA 模式扫描周边 AP，并通过网页显示 SSID/BSSID/RSSI 与估计距离。

## 原理

设备以 APSTA 模式启动自己的热点（`WIFI_MODE_APSTA`），
STA 只做扫描不连接。扫描任务用 `esp_wifi_scan_start` /
`esp_wifi_scan_get_ap_records` 收集 AP 列表。启动时 10 秒
标定：每 1 秒扫描一次，取最强 RSSI 平均值，按已知距离
（默认 2 m）拟合路径损耗指数 `n`，`n = (P0 - RSSI) /
(10 * log10(d))`，`P0 = -40 dBm`。之后距离估计用
`d = 10^((P0 - RSSI) / (10 * n))`。HTTP 任务用 lwIP socket
在端口 80 提供网页表格，每 5 秒刷新一次扫描结果。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_WIFI_RSSI_AP_SSID` | `lane-esp32-rssi` | 热点 SSID |
| `CONFIG_WIFI_RSSI_AP_PASSWORD` | `rssi-demo-2026` | 演示密码，须改成自己的密码 |
| `CONFIG_WIFI_RSSI_AP_CHANNEL` | 1 | 范围 1–13 |
| `CONFIG_WIFI_RSSI_SCAN_INTERVAL_MS` | 5000 | 范围 1000–60000 |
| `CONFIG_WIFI_RSSI_CALIB_DISTANCE_M` | 2 | 范围 1–20；标定距离 |
| 标定时长 | 10000 ms，每 1 秒采样 | 取最强 RSSI 平均 |
| `P0` | −40 dBm | 1 m 参考 RSSI |
| `n` 钳制 | 1.5–6.0 | 无 AP 时默认 n=3.0 |

### 距离估计公式

- 标定：`n = (P0 − avg_RSSI) / (10 × log10(d))`，
  其中 `d` 为标定距离；`d > 1` 才拟合。
- 估计：`d = 10^((P0 − RSSI) / (10 × n))`。
- AP 列表上限 `MAX_APS` 32；扫描失败打印
  `Scan failed`。

### 故障排查

- 无 AP：`Calibration skipped: no APs seen; using n=3.0`；
  先确认周围有 AP，再查扫描。
- 网页无表格：HTTP 监听失败打印
  `HTTP bind/listen failed`；先查端口 80
  与 AP 是否启动。
- 距离估计偏：标定距离与实际放置距离
  不符时，改 `CONFIG_WIFI_RSSI_CALIB_DISTANCE_M`
  后重新烧录。

### 扫描与网页语义与边界

- `calibrate` 每轮只取最强 RSSI 参与平均，
  `elapsed` 按 `CALIB_SAMPLE_MS` 累加而非实测
  耗时，所以实际采样轮数约 10 次，扫描慢时更少。
  标定距离 `d <= 1` 时 `path_loss_n` 保持默认
  3.0，但仍打印 `Calibration done`；`n` 钳制
  1.5–6.0，`samples == 0` 时跳过标定。
- `run_scan` 同步扫描，`num > 32` 时截断为
  `MAX_APS` 32；`esp_wifi_scan_get_ap_records`
  失败或 `num == 0` 时 `ap_count` 置 0。`scan_task`
  与 `http_server_task` 共用全局 `ap_list` /
  `ap_count`，无互斥；网页显示的是最近一次扫描。
- HTTP 只读请求头 256 字节并忽略返回值；
  页面缓冲 4096 字节，行数受 `off < sizeof(page)
  - 200` 限制；`listen` backlog 3，绑定
  `INADDR_ANY`，应答为 `HTTP/1.0`。STA 侧只
  配置模式，不设置 STA 连接配置。

### 任务与启动语义与边界

- `scan_task` 先 `calibrate()` 再循环
  `run_scan`；`http_server_task` 在
  `app_main` 创建时以栈 4096、优先 5
  启动，与 `scan_task` 并行。两个任务
  共用全局 `ap_list`/`ap_count`，无锁。
- `run_scan` 用同步扫描（`esp_wifi_scan_start`
  第二参数 `true`）；`esp_wifi_scan_get_ap_num`
  失败或 `num == 0` 时 `ap_count` 置 0。
  `estimate_distance` 用 `powf` 与
  `path_loss_n`，`P0_DBM` 为 −40。
- `app_main` 先创建 AP 与 STA netif，再
  `esp_wifi_set_mode(WIFI_MODE_APSTA)` 与
  `esp_wifi_set_config(WIFI_IF_AP, ...)` 后
  `esp_wifi_start`；`wifi_cfg` 只填 AP
  字段，STA 字段未设。HTTP `accept` 失败
  时 `continue`，`read` 返回值被忽略，
  页面以 `write` 两次发送。

### 初始化与页面语义与边界

- `app_main` 先初始化 NVS、netif 与
  事件循环，再初始化 WiFi、创建
  AP 与 STA netif；`esp_wifi_set_mode`
  用 `WIFI_MODE_APSTA`，`wifi_cfg`
  只填 AP 字段（SSID、密码、频道、
  `WPA2_PSK`），然后 `esp_wifi_start`。
  每步均用 `ESP_ERROR_CHECK`。
- `calibrate` 的 `elapsed` 按
  `CALIB_SAMPLE_MS`（1000）累加，
  与实际扫描耗时无关；`sum_rssi` 以
  整数累加，`avg_rssi` 以 `samples`
  除，`samples == 0` 时跳过标定。
  `d > 1.0f` 才拟合 `path_loss_n`，
  钳制 1.5–6.0；`d <= 1` 时仍打印
  `Calibration done`。
- `http_server_task` 的 `header` 为
  128 字节，`Content-Length` 取
  `off`；页面 `snprintf` 每次受
  `sizeof(page) - off` 限制，行循环
  受 `off < sizeof(page) - 200` 限制。
  `scan_task` 与 `http_server_task`
  共用全局 `ap_list`/`ap_count`，
  无任何同步。

### 扫描与页面语义与边界

- `run_scan` 的 `scan_config` 以
  `{0}` 初始化；`num` 初值 0，
  `got` 以 `num` 赋值。`esp_wifi_scan_get_ap_records`
  失败或 `num == 0` 时 `ap_count`
  置 0。`estimate_distance` 以
  `powf(10.0f, ...)` 计算，`path_loss_n`
  初值 3.0f。
- `calibrate` 的 `samples` 与
  `sum_rssi` 初值 0，`elapsed` 初值
  0；`best` 以 `ap_list[0].rssi`
  初始化后逐个比较。`avg_rssi` 以
  `samples` 除；`d > 1.0f` 才拟合
  并钳制 1.5–6.0。
- `http_server_task` 的 `addr` 以
  `INADDR_ANY` 与 `HTTP_PORT`（80）
  绑定；`req[256]` 预置零值，
  `r` 以 `(void)` 忽略。`page[4096]`
  以 `snprintf` 填充，`header[128]`
  的 `Content-Length` 取 `off`；
  两次 `write` 发送。

## 接线

不需要外部器件。热点 SSID 默认 `lane-esp32-rssi`，密码默认
`rssi-demo-2026`——这是演示值，不是默认/厂商凭证；请在
`sdkconfig.defaults` 或 `menuconfig` 中改成自己的密码后再用。

### 接线要点

- APSTA 模式：AP 只供网页访问，STA 只
  扫描不连接；不需要外接器件。

## 预期行为

烧录后串口先打印 10 秒标定结果（如 `path-loss exponent
n=2.85`），随后每 5 秒打印每个 AP 的 SSID/BSSID/RSSI 与
估计距离。连接热点后打开 `http://192.168.4.1/` 查看网页。

### 预期输出示例

```text
APSTA ready: hotspot "lane-esp32-rssi" on channel 1
Calibration done: avg RSSI -52.0 dBm at 2 m -> path-loss exponent n=2.85
AP MyWifi BSSID 11:22:33:44:55:66 RSSI -52 dBm est 2.0 m
HTTP server listening on port 80
```

## 构建

```bash
cd examples/esp32s3/wifi-rssi
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：连接热点、打开网页确认 AP 表格与串口扫描一致；
在标定距离放置设备时估计距离应接近标定距离。

### 验证要点

- 10 秒标定后打印 `n`；随后每 5 秒
  打印 AP 表与估计距离。
- 网页表格与串口扫描一致；标定距离
  放置时估计距离接近标定距离。

## 状态

构建 VERIFIED（Round 7）。扫描、网页与距离估计未烧录验证，
记 INCONCLUSIVE，未运行的验证明说未运行。
