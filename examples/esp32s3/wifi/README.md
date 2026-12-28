# wifi — ESP32-S3

## 目的

演示 WiFi 连接并做一次 HTTP GET。

## 原理

使用 `esp_wifi.h` 的 WiFi 驱动和 lwIP 套接字。`app_main` 初始化
NVS、netif 和事件循环,注册 `WIFI_EVENT` 与 `IP_EVENT` 处理器,
用 `esp_wifi_connect` 连接配置的 AP;收到 `IP_EVENT_STA_GOT_IP`
后启动 `http_get_task`,它用 `getaddrinfo` 解析主机、用
`socket`/`connect`/`write`/`read` 发起 HTTP GET 并打印响应。
关键参数:SSID 与密码占位(`WIFI_SSID`/`WIFI_PASSWORD`),最大
重连 5 次,HTTP 主机 `example.com`、端口 80。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_WIFI_SSID` / `_PASSWORD` | `YOUR_SSID` / `YOUR_PASSWORD` | 占位值；须填真实 SSID/密码 |
| `CONFIG_WIFI_MAX_RETRY` | 5 | 范围 0–20；超限后停止重连并释放信号量 |
| `CONFIG_WIFI_HTTP_HOST` / `_PORT` | `example.com` / `80` | HTTP GET 目标 |
| 连接等待 | 30000 ms | `xSemaphoreTake` 超时；占位凭据时打印超时并退出 |
| 读超时 | 5 秒 | `SO_RCVTIMEO` |
| 重试间隔 | DNS 失败 1 s，连接失败 4 s | 循环重试 |

`wifi_event_handler`：断开时计数并重连，超限停止；
`IP_EVENT_STA_GOT_IP` 时重置计数并打印 IP。`http_get_task`
以 `HTTP/1.0` 发请求，逐 64 字节读响应并打印；读完
后等 10 秒再重复。

### 故障排查

- 连接超时：SSID/密码为占位值；先填
  真实凭据再烧录。
- DNS 失败：打印 `DNS lookup failed` 后
  1 秒重试；先查网络与主机名。
- 连接失败：打印 `Socket connect failed`
  后 4 秒重试；先查端口与主机。

## 接线

不需要外部器件;需要一个可接入的 WiFi AP。真实 SSID 与密码由
owner 提供,当前 `sdkconfig.defaults` 里是占位值
`YOUR_SSID`/`YOUR_PASSWORD`,在此状态下连接行为记
INCONCLUSIVE。

| 设置 | 默认 | 可配置项 |
| --- | --- | --- |
| SSID | `YOUR_SSID` | `CONFIG_WIFI_SSID` |
| 密码 | `YOUR_PASSWORD` | `CONFIG_WIFI_PASSWORD` |
| 最大重连 | 5 | `CONFIG_WIFI_MAX_RETRY` |
| HTTP 主机 | `example.com` | `CONFIG_WIFI_HTTP_HOST` |
| HTTP 端口 | `80` | `CONFIG_WIFI_HTTP_PORT` |

用 `idf.py menuconfig` 在 *WiFi HTTP GET Configuration* 里改
SSID、密码或主机,或直接编辑 `sdkconfig.defaults`。

### 接线要点

- STA 模式，通道 1，WPA2-PSK；不需要
  外接器件。

## 预期行为

烧录后,先打印连接日志和 IP 地址,例如:

```text
I (xxx) wifi_http_get: Got IP: 192.168.1.10
I (xxx) wifi_http_get: DNS lookup succeeded. IP=93.184.216.34
```

然后打印 HTTP 响应正文。若 SSID/密码是占位值,会在 30 秒后
打印连接超时日志。

### 预期输出示例

```text
Connecting to SSID "YOUR_SSID" (placeholder config)
WiFi connection timed out — placeholder SSID/password or AP unavailable
```

## 构建

```bash
cd examples/esp32s3/wifi
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`,已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行:

```bash
idf.py flash monitor
```

验证:先把真实 SSID/密码填进 `sdkconfig.defaults`,再烧录;
确认串口打印 `Got IP` 和 HTTP 响应。

### 验证要点

- 填真实凭据后连接打印 `Got IP`；
  DNS 成功打印 IP；HTTP 响应逐字节
  打印。
- 重连超限后打印 `stop reconnecting`。

## 状态

构建 VERIFIED(Round 4)。连接与 HTTP GET 未烧录验证,记
INCONCLUSIVE(占位凭据),未运行的验证明说未运行。
