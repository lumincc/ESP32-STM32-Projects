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

## 预期行为

烧录后,先打印连接日志和 IP 地址,例如:

```text
I (xxx) wifi_http_get: Got IP: 192.168.1.10
I (xxx) wifi_http_get: DNS lookup succeeded. IP=93.184.216.34
```

然后打印 HTTP 响应正文。若 SSID/密码是占位值,会在 30 秒后
打印连接超时日志。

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

## 状态

构建 VERIFIED(Round 4)。连接与 HTTP GET 未烧录验证,记
INCONCLUSIVE(占位凭据),未运行的验证明说未运行。
