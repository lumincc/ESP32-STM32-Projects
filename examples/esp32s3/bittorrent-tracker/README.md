# bittorrent-tracker

## 目的

在 ESP32-S3 上运行一个纯软件的 HTTP BitTorrent
跟踪器：客户端向 announce 端口（6969）发送
`GET /announce?...` 请求，跟踪器维护内存中的
peer 数据库并以 bencode 形式返回 peer 列表；
Web 仪表盘（端口 80）展示当前 torrent 与 peer
状态。无外设接线，适合局域网内测试与学习。

## 原理

- WiFi STA 加入配置的网络后启动两个 lwIP TCP
  服务：announce（6969）与仪表盘（80），以及
  一个每 30 秒运行一次的过期任务。
- Announce 解析：读取请求行后的查询字符串，
  百分号解码 `info_hash` 与 `peer_id`（各须为
  20 字节）、`port`、`uploaded`、`downloaded`、
  `left`、`compact`、`event`、`ip`。缺失或格式
  错误时返回 bencode `failure reason`（HTTP 400）。
- Peer 数据库为内存表：最多
  `BT_TRACKER_MAX_TORRENTS` 个 torrent、每个
  最多 `BT_TRACKER_MAX_PEERS` 个 peer，按
  `info_hash` 查找或新建，按 `peer_id` 更新或
  追加；`event=stopped` 时移除该 peer。超过
  `BT_TRACKER_PEER_TTL_S` 未见的 peer 被过期
  任务清掉，空 torrent 一并移除。所有访问均
  由互斥锁保护。
- 响应为 bencode 字典，键按字母序排列：
  `complete`（`left == 0` 的 peer 数）、
  `incomplete`、`interval`（`BT_TRACKER_INTERVAL`）、
  `peers`。`compact=1` 时 `peers` 为二进制串
  （每 peer 4 字节 IP + 2 字节大端端口）；否则
  为字典列表（`ip`、`peer id`、`port`）。请求者
  自身不出现在返回列表中。
- 仪表盘在端口 80 返回 HTML：torrent 表
  （info_hash 十六进制、seeder/leecher 数、peer
  数）与 peer 表（peer_id、IP、端口、`left`、
  上/下载量、存活秒数）。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| 无外设 | — | — |

纯软件实例；仅需 WiFi 网络。`BT_TRACKER_WIFI_SSID` /
`BT_TRACKER_WIFI_PASSWORD` 可在 `menuconfig` 或
`sdkconfig.defaults` 中配置。

## 预期行为

- 启动打印 `got IP ...` 后，announce 监听
  6969、仪表盘监听 80。
- 客户端 announce 后串口打印一行
  `announce info_hash=... port=... event=... peers=...`，
  并收到包含其他 peer 的 bencode 响应。
- 浏览器打开 `http://<设备 IP>/` 可看到当前
  torrent 与 peer 列表；peer 超过 TTL 后自动消失。

## 构建

```sh
source ~/esp/esp-idf/export.sh
cd examples/esp32s3/bittorrent-tracker
idf.py build
```

## 烧录与验证

```sh
idf.py flash monitor
```

在局域网内把 `http://<设备 IP>:6969/announce`
加入 torrent 客户端的 tracker 列表，观察串口
announce 日志与仪表盘页面。硬件未在自动化
会话中烧录与观察，行为状态为 `INCONCLUSIVE`。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建
  0 个 `warning:`，`bittorrent-tracker.bin` 0xb8ff0 字节）。
- 硬件行为：`INCONCLUSIVE`（未烧录、未上板观察）。
- 限制：仅 HTTP announce（无 UDP tracker）；peer
  数据库为易失内存表，断电即清空；无持久化与
  身份认证，仅适合局域网测试。实现为独立重写，
  未复制参考仓库代码。
