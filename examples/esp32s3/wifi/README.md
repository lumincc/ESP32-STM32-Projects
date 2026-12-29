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

### 连接与请求语义与边界

- 断开事件计数 `retry_count++`；当
  `CONFIG_WIFI_MAX_RETRY >= 0` 且
  `retry_count > CONFIG_WIFI_MAX_RETRY` 时
  打印 `stop reconnecting` 并给 `ip_sem`，
  `app_main` 的 30 秒等待随即被唤醒并
  继续启动 `http_get_task`。拿 IP 时
  `retry_count` 复位为 0。
- `http_get_task` 用 `AF_INET`/`SOCK_STREAM`
  提示调 `getaddrinfo`，只用 `res` 的首条
  记录；请求固定 256 字节缓冲、HTTP/1.0
  且 `Host` 带端口。`SO_RCVTIMEO` 设为
  5 秒；响应逐 64 字节 `read` 后 `putchar`
  原样打印，`r > 0` 时循环，结束后等
  10 秒再重复。DNS 与套接字分配失败等
  1 秒，连接/发送/超时设置失败等 4 秒。
- WiFi 频道硬编码为 1，认证方式为
  `WPA2_PSK`；`CONFIG_WIFI_HTTP_PORT` 为
  字符串配置。`app_main` 只在信号量
  30 秒超时时返回，未连接时不启动 HTTP
  任务。

### 初始化与任务语义与边界

- `app_main` 先 `nvs_flash_init`、
  `esp_netif_init`、`esp_event_loop_create_default`，
  再创建 `ip_sem` 与 `esp_wifi_init`，
  创建 STA netif 并注册 `WIFI_EVENT` 与
  `IP_EVENT` 处理器；每一步均用
  `ESP_ERROR_CHECK`。
- `wifi_cfg` 只填 AP 字段（SSID、密码、
  频道 1、`WPA2_PSK`）；`esp_wifi_set_mode`
  用 `WIFI_MODE_STA`，随后 `esp_wifi_set_config`
  与 `esp_wifi_connect`。`xSemaphoreTake`
  上限 30000 ms，超时直接返回，
  `http_get_task` 不创建。
- `http_get_task` 以栈 4096、优先 5
  创建；`request` 缓冲 256 字节，
  `snprintf` 固定 HTTP/1.0 请求；
  `freeaddrinfo(res)` 在连接成功后
  调用，失败路径在 `continue` 前调用。

### 配置与请求语义与边界

- `wifi_event_handler` 的 `arg` 与
  `base` 均被忽略；`ip_sem` 与
  `retry_count` 为静态全局变量，
  `retry_count` 初值 0。`http_get_task`
  的 `hints` 只设 `ai_family` 与
  `ai_socktype`，`request` 在任务
  入口一次性 `snprintf`。
- `http_get_task` 的 `res` 初值
  `NULL`；`err != 0 || res == NULL`
  时等 1 秒后 `continue`。`addr`
  取 `res` 首条记录的 `sin_addr`；
  `s < 0` 时先 `freeaddrinfo(res)`
  再等 1 秒。`write` 失败与
  `setsockopt` 失败均等 4 秒。
- 读循环 `recv_buf[64]` 每轮
  `memset` 后读 `sizeof(recv_buf) - 1`；
  `r <= 0` 时退出循环并打印
  `Last read=%d errno=%d`，随后
  `close(s)` 并等 10 秒。`ip_sem`
  为二进制信号量，`xSemaphoreTake`
  上限 30000 ms。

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
