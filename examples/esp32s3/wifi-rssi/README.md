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

## 接线

不需要外部器件。热点 SSID 默认 `lane-esp32-rssi`，密码默认
`rssi-demo-2026`——这是演示值，不是默认/厂商凭证；请在
`sdkconfig.defaults` 或 `menuconfig` 中改成自己的密码后再用。

## 预期行为

烧录后串口先打印 10 秒标定结果（如 `path-loss exponent
n=2.85`），随后每 5 秒打印每个 AP 的 SSID/BSSID/RSSI 与
估计距离。连接热点后打开 `http://192.168.4.1/` 查看网页。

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

## 状态

构建 VERIFIED（Round 7）。扫描、网页与距离估计未烧录验证，
记 INCONCLUSIVE，未运行的验证明说未运行。
