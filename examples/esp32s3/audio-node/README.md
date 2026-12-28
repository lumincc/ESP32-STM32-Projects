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

## 预期行为

烧录后连接 WiFi，随后音频任务以 16 kHz 采集、UDP 发送
与本地播放；串口打印连接与启动日志。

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

## 状态

构建 VERIFIED（Round 9）。硬件音频未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
