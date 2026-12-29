# wifi-observatory — ESP32-S3

## 目的

在 ESP32-S3 上运行一个纯软件 Wi-Fi 观测站：后台任务周期性扫描周边 AP，
通过浏览器仪表盘与版本化 JSON API（`/api/v1/`）展示最近一次完整扫描的
结果。无外设接线。

## 原理

- 设备打开自己的热点（默认 `lane-esp32-obs`，信道 1）；`OBS_STA_SSID`
  非空时以 APSTA 模式同时作为 STA 加入该网络，空时仅 AP 模式。
- 扫描任务调用 `esp_wifi_scan_start(..., false)` 发起非阻塞扫描，
  等待 `WIFI_EVENT_SCAN_DONE`（带 15 秒超时），再用
  `esp_wifi_scan_get_ap_num` / `esp_wifi_scan_get_ap_records` 取结果；
  只有完整扫描成功后才在互斥锁下发布快照（generation 递增、
  记录完成时刻），然后休眠 `OBS_SCAN_INTERVAL_MS`（默认 5000 ms）。
  快照上限为 `OBS_MAX_APS`（默认 32），超出的 AP 截断。
- HTTP 服务用 lwIP 原始 socket 在端口 80 监听，每次请求读一次请求头、
  应答后关闭连接。`GET /` 返回内嵌 HTML，页面内 JS 每 2 秒轮询
  `/api/v1/scan` 并用 `textContent` 渲染 SSID、BSSID、信道、RSSI、
  认证模式表格。`GET /api/v1/scan` 返回
  `{"version":1,"generation":N,"timestamp_ms":T,"count":K,"aps":[...]}`，
  SSID 中的反斜杠与双引号做 JSON 转义，响应体为按 `OBS_MAX_APS`
  预留容量的堆缓冲。`GET /api/v1/status` 返回运行时间、扫描间隔、
  上限、最近扫描的 generation 与计数、STA 是否已连接。未知路径返回
  404 文本。写操作忽略返回值，避免 SIGPIPE 中断任务。

## 接线

不需要外部器件。仅用板载 Wi-Fi。热点 SSID 与密码默认为
`lane-esp32-obs` / `obs-demo-2026`，这是演示值而非默认凭证；
请在 `sdkconfig.defaults` 或 `menuconfig` 中改成自己的值。

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| 无外设 | — | `OBS_AP_SSID`、`OBS_AP_PASSWORD`、`OBS_AP_CHANNEL`、`OBS_SCAN_INTERVAL_MS`、`OBS_MAX_APS`、`OBS_STA_SSID`、`OBS_STA_PASSWORD` |

## 预期行为

- 启动后串口打印 `Ready: hotspot "lane-esp32-obs" on channel 1, AP-only`
  （配置了 STA 时为 `, STA joining`），随后 `HTTP server listening on port 80`。
- 每次扫描完成打印 `Scan N complete: K APs`。
- 连接热点后打开 `http://192.168.4.1/` 查看仪表盘，表格每 2 秒刷新；
  `curl http://192.168.4.1/api/v1/scan` 返回最近一次完整扫描的 JSON，
  `http://192.168.4.1/api/v1/status` 返回状态 JSON，未知路径返回 404。

## 构建

```bash
cd examples/esp32s3/wifi-observatory
source ~/esp/esp-idf/export.sh
idf.py fullclean
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：连接热点后打开 `http://192.168.4.1/`，确认表格随扫描更新；
用 `curl` 检查 `/api/v1/scan` 与 `/api/v1/status` 的 JSON 形状，
并确认未知路径返回 404。硬件行为尚未在上板上验证。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建，退出码 0，
  0 个 `warning:`，`wifi-observatory.bin` 为 0xb9130 字节即 758064 字节）。
- 硬件行为：INCONCLUSIVE。未烧录、未上板观察，未运行硬件验证。
