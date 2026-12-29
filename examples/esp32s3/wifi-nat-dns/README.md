# wifi-nat-dns — ESP32-S3

## 目的

在 ESP32-S3 上实现 Wi-Fi NAT 与 DNS 中继的可达子集:STA 加入上游
2.4 GHz 网络,AP 为下游设备提供本地子网与 DHCP,DNS 中继把 AP 侧的
UDP/53 查询转发给上游解析器。

NAT 本身不在本实例范围内。ESP-IDF v5.5.6 没有 `lwip_nat`,也没有
`esp_netif` NAT API,因此本实例只实现 AP + DHCP + DNS 中继,不做
地址转换与端口映射。

## 原理

`main.c` 先用 `esp_netif_init`、`esp_event_loop_create_default` 与
`nvs_flash_init` 完成初始化,再创建默认 AP 与 STA netif。AP netif 用
`NAT_DNS_AP_IP`(默认 `192.168.4.1`)、掩码 `255.255.255.0`、网关等于
AP 地址设置静态地址,并启动 DHCP 服务器。Wi-Fi 以 APSTA 模式启动:
AP 用 `NAT_DNS_AP_SSID` 与 `NAT_DNS_AP_PASSWORD` 配 WPA2-PSK,最大
4 个连接,信道 1;STA 用 `NAT_DNS_STA_SSID` 与 `NAT_DNS_STA_PASSWORD`
加入上游网络。STA 断开后由一次性 `esp_timer` 延迟 2 秒重连。

Wi-Fi 事件处理、DNS 中继任务与心跳任务共享一个互斥锁保护的
`net_state_t`:STA 连接状态与 IP、上游 DNS(有效标志)、AP 客户端数
与 DNS 中继计数(查询、转发、失败)。`IP_EVENT_STA_GOT_IP` 时从
`esp_netif_get_dns_info` 取上游 DNS;`NAT_DNS_UPSTREAM` 是非空的 IPv4
字面量时优先用它。DNS 中继任务在 `0.0.0.0:NAT_DNS_PORT`(默认 53)
上监听 UDP,以 500 ms 的 `poll` 超时收包,每次查询用一个短生命周期的
上游 UDP 套接字转发,最长等待 `NAT_DNS_TIMEOUT_MS`(默认 2000 ms),
然后把响应原样发回客户端;上游 DNS 尚未就绪时记录
`no upstream DNS yet` 并丢弃。心跳任务每 10 秒用
`esp_wifi_ap_get_sta_list` 刷新 AP 客户端数并打印状态快照。

## 接线

不需要外部器件。ESP32-S3 通过 Wi-Fi 射频与上游网络及下游设备通信,
供电与烧录走开发板 USB。

| 信号 | 默认 | 可配置项 |
| --- | --- | --- |
| STA 上游网络 | 空(仅 AP 模式) | `CONFIG_NAT_DNS_STA_SSID`、`CONFIG_NAT_DNS_STA_PASSWORD` |
| AP SSID / 密码 | `ESP32-NAT` / `12345678` | `CONFIG_NAT_DNS_AP_SSID`、`CONFIG_NAT_DNS_AP_PASSWORD` |
| AP 地址 | `192.168.4.1` | `CONFIG_NAT_DNS_AP_IP` |
| DNS 中继端口 | 53 | `CONFIG_NAT_DNS_PORT` |
| 上游响应超时 | 2000 ms | `CONFIG_NAT_DNS_TIMEOUT_MS` |

用 `idf.py menuconfig` 在 *WiFi NAT DNS Configuration* 里改参数,或直接
编辑 `sdkconfig.defaults`。

## 预期行为

启动后串口打印就绪行:

```text
I (xxx) wifi-nat-dns: WiFi NAT DNS ready: STA SSID '<上游 SSID>', AP SSID 'ESP32-NAT' at 192.168.4.1, DNS relay :53
```

STA 拿到 IP 后打印 `STA got IP: ...`;`NAT_DNS_STA_SSID` 为空时打印
AP-only 警告,STA 不加入任何网络。每 10 秒打印一行心跳,包含 STA
状态、STA IP、上游 DNS、AP 客户端数与 DNS 计数。AP 侧客户端通过
DHCP 拿到 `192.168.4.0/24` 的地址;DNS 查询被转发并计数,上游 DNS
未就绪时查询被丢弃并计入失败。AP 侧设备经此设备访问上游网络时
不会获得 NAT 转发,这是 v5.5.6 的降级,见状态一节。

## 构建

```bash
cd examples/esp32s3/wifi-nat-dns
source ~/esp/esp-idf/export.sh
idf.py fullclean
idf.py build
```

目标为 `esp32s3`,已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行,本实例未在硬件上烧录:

```bash
idf.py flash monitor
```

验证:确认就绪行与 `STA got IP` 日志;用一台设备连上 AP,确认 DHCP
拿到 `192.168.4.0/24` 地址;对 `192.168.4.1:53` 发 DNS 查询,确认心跳
里的 `forwarded` 计数增长;断开上游后确认 STA 2 秒后重连。

## 状态

构建 VERIFIED(Round 58,ESP-IDF v5.5.6):`idf.py fullclean && idf.py build`
退出码 0,`warning:` 出现 0 次,`wifi-nat-dns.bin` 大小 0xbbc70(769136
字节)。硬件未烧录验证,记 INCONCLUSIVE。

NAT 降级:ESP-IDF v5.5.6 没有 `lwip_nat`,也没有 `esp_netif` NAT API,
因此本实例只提供 AP + DHCP + DNS 中继,不提供 NAT。需要地址转换时
应在上游路由器或更高层完成。
