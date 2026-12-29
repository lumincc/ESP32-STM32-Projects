# audio-node — ESP32-S3

## 目的

演示网络音频节点：INMP441 麦克风采集、MAX98357 喇叭
播放，并经 UDP 发送音频帧。

## 原理

I2S STD 模式（主模式，16 kHz、16 bit、单声道、MSB），
TX 与 RX 共用同一控制器。音频任务读 RX 帧后经 UDP
发送给配置的对端，并把同一帧写入 TX 播放（本地回放）。
WiFi 以 STA 连接，连接成功后才启动 I2S 与音频任务。
MQTT 为可选，当前实现只做 UDP。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| 采样率 | 16000 Hz | 固定宏 `SAMPLE_RATE_HZ` |
| 帧大小 | 320 字节 | `FRAME_BYTES`，即 10 ms 音频 |
| WiFi 连接超时 | 30000 ms | `xSemaphoreTake` 超时；占位 SSID 时打印超时并退出 |
| UDP 对端 | `192.168.1.100:5000` | `CONFIG_AUDIO_NODE_PEER_IP` / `CONFIG_AUDIO_NODE_UDP_PORT` |
| 数据格式 | 16 bit, 单声道, MSB | `I2S_STD_MSB_SLOT_DEFAULT_CONFIG` |

音频任务读 RX 后先 `sendto` 再 `i2s_channel_write`；
任一失败只打印警告并继续循环。WiFi 断开时
`wifi_event_handler` 自动重连。

### 故障排查

- WiFi 连接超时：SSID/密码为占位值
  `YOUR_SSID`/`YOUR_PASSWORD`；改成真实
  配置后重新烧录。
- UDP 无帧：确认对端 IP/端口与 WiFi
  已连接；发送失败打印 `UDP send failed`。
- 无声音：确认 MAX98357 DOUT 接线与
  I2S 使能；麦克风 DIN 只读电平。

### 音频流语义与边界

- `audio_task` 每轮读 `FRAME_BYTES` 320 字节
  （16 kHz 单声道 16 bit 的 10 ms）；读失败或
  `got == 0` 时直接跳过该轮，不发送、不播放。
  读成功后先 `sendto` 再 `i2s_channel_write`；
  任一失败只打印警告，循环继续，不重试。
- UDP 套接字创建失败时任务直接返回；
  `inet_pton` 的返回值未检查。采样率固定为
  宏 `SAMPLE_RATE_HZ` 16000 Hz，不是 Kconfig
  项；WiFi 频道硬编码为 1，认证方式为
  `WPA2_PSK`。
- `app_main` 用二进制信号量等 WiFi 拿 IP，
  上限 30000 ms；超时打印占位 SSID 提示并
  返回，I2S 与音频任务不启动。断开事件只触发
  `esp_wifi_connect()` 重连；MQTT 未实现。

### 任务与事件语义与边界

- `wifi_event_handler` 只处理
  `WIFI_EVENT_STA_DISCONNECTED` 与
  `IP_EVENT_STA_GOT_IP`；断开时直接
  `esp_wifi_connect()`，无计数上限；
  拿 IP 时给 `ip_sem`。`app_main` 注册
  `ESP_EVENT_ANY_ID` 两个事件。
- `audio_task` 用 `xTaskCreate` 栈 4096、
  优先 5；UDP 套接字创建失败时任务
  直接返回，`inet_pton` 返回值未检查。
  `i2s_channel_read` 超时 1000 ms，
  `got == 0` 时跳过；`i2s_channel_write`
  失败只打印 `I2S write failed`。
- `init_i2s` 用 `I2S_CHANNEL_DEFAULT_CONFIG`
  （`I2S_NUM_AUTO`、主模式）创建 TX/RX
  通道对，两通道共用同一 `std_cfg`；
  `app_main` 的 `xSemaphoreTake` 上限
  30000 ms，超时后直接返回。

### 初始化与连接语义与边界

- `app_main` 先初始化 NVS、netif 与
  事件循环，再建二进制信号量
  `ip_sem`、初始化 WiFi、创建 STA
  netif，并注册 `WIFI_EVENT` 与
  `IP_EVENT` 的 `ESP_EVENT_ANY_ID`
  处理；每步均用 `ESP_ERROR_CHECK`。
  `wifi_cfg` 仅填 AP 字段（SSID、
  密码、频道 1、`WPA2_PSK`），
  然后 `esp_wifi_set_mode` 与
  `esp_wifi_set_config`、`esp_wifi_connect`。
- `audio_task` 先建 UDP 套接字，
  失败直接返回；`inet_pton` 返回值
  未检查。`peer` 的 `sin_family`
  为 `AF_INET`，`sin_port` 用
  `htons(CONFIG_AUDIO_NODE_UDP_PORT)`。
  `frame[FRAME_BYTES]` 未初始化，
  读成功后以 `got` 字节发送与播放。
- `init_i2s` 与 `i2s-test` 共用
  `I2S_CHANNEL_DEFAULT_CONFIG` 与
  `I2S_STD_MSB_SLOT_DEFAULT_CONFIG`
  结构；`invert_flags` 的 `bclk_inv`
  与 `ws_inv` 均为 false。`xTaskCreate`
  在 `init_i2s` 之后执行，日志打印
  在任务创建之后。

### 配置与帧语义与边界

- `wifi_event_handler` 的 `arg`
  与 `base` 均被忽略；`ip_sem` 与
  `tx_chan`/`rx_chan` 为静态全局，
  `ip_sem` 以 `xSemaphoreCreateBinary`
  创建。`init_cfg` 用
  `WIFI_INIT_CONFIG_DEFAULT()`，
  `netif_cfg` 用
  `ESP_NETIF_INHERENT_DEFAULT_WIFI_STA()`。
- `wifi_cfg` 的 `ap` 字段填 SSID、
  密码、频道 1 与 `WPA2_PSK`；
  `esp_wifi_set_mode` 用
  `WIFI_MODE_STA`。`xSemaphoreTake`
  上限 30000 ms，超时打印占位
  提示并返回。
- `audio_task` 的 `frame[FRAME_BYTES]`
  未初始化；`got` 初值 0，读失败
  或 `got == 0` 时 `continue`。
  `sendto` 失败打印 `errno`；
  `i2s_channel_write` 的 `sent`
  初值 0，失败只打印 `I2S write failed`。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| I2S BCLK | GPIO 5 | `CONFIG_AUDIO_NODE_BCLK_GPIO` |
| I2S WS | GPIO 6 | `CONFIG_AUDIO_NODE_WS_GPIO` |
| MAX98357 DOUT | GPIO 7 | `CONFIG_AUDIO_NODE_DOUT_GPIO` |
| INMP441 DIN | GPIO 17 | `CONFIG_AUDIO_NODE_DIN_GPIO` |
| INMP441 VCC/GND | 3.3 V / GND | — |
| MAX98357 VCC/GND | 3.3 V / GND | — |

UDP 对端默认 `192.168.1.100:5000`，可用
`CONFIG_AUDIO_NODE_PEER_IP` / `CONFIG_AUDIO_NODE_UDP_PORT`
修改。WiFi SSID/密码为占位值，须改成真实配置。

### 接线要点

- BCLK/WS 共享；DOUT 驱动 MAX98357，
  DIN 读 INMP441。
- WiFi STA 连接成功后才启动 I2S 与
  音频任务；未连接时音频不启动。

## 预期行为

烧录后连接 WiFi，随后音频任务以 16 kHz 采集、UDP 发送
与本地播放；串口打印连接与启动日志。

### 预期输出示例

```text
Got IP
Streaming UDP audio to 192.168.1.100:5000
Audio node ready: INMP441 DIN GPIO 17, MAX98357 DOUT GPIO 7, 16000 Hz/16-bit
```

## 构建

```bash
cd examples/esp32s3/audio-node
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认 WiFi 连接、UDP 接收端收到帧；喇叭播放
与麦克风采集对应。

### 验证要点

- WiFi 连接成功打印 `Got IP` 后启动
  I2S；超时则改 SSID/密码。
- UDP 接收端应收到 320 字节帧；本地
  喇叭播放同一帧。

## 状态

构建 VERIFIED（Round 9）。硬件音频未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
