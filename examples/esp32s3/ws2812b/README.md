# ws2812b — ESP32-S3

## 目的

演示 WS2812B LED 灯带经 ESP-IDF RMT TX 驱动，并以
彩虹渐变图案验证时序。

## 原理

使用 `driver/rmt_tx.h` 的 RMT TX 通道（默认 GPIO 38，
`CONFIG_WS2812B_RESOLUTION_HZ` 默认 10000000 Hz，即
1 tick = 0.1 us）。`rmt_simple_encoder` 回调把每个字节
按 MSB 先发送：`0` 为 0.3 us 高 / 0.9 us 低，
`1` 为 0.9 us 高 / 0.3 us 低；数据顺序为 G、R、B。
帧末发送 50 us 复位低电平。主循环以
`CONFIG_WS2812B_FRAME_MS`（默认 50 ms）间隔以正弦
函数生成彩虹图案，`rmt_transmit` 后 `rmt_tx_wait_all_done`
等待完成。独立实现重写，参考 MIT 的
`grzegorzwozny/ESP32-WS2812B`（WS2812B.c/.h + examples）
结构；ESP-IDF 5.5 自带 `led_strip_simple_encoder` 示例
的时序与本实例一致。灯带可用性未确认。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| WS2812B DIN | GPIO 38 | `CONFIG_WS2812B_GPIO` |
| WS2812B VCC | 5 V | — |
| WS2812B GND | GND | — |
| LED 数量 | 24 | `CONFIG_WS2812B_LED_COUNT` |
| RMT 分辨率 | 10000000 Hz | `CONFIG_WS2812B_RESOLUTION_HZ` |
| 帧间隔 | 50 ms | `CONFIG_WS2812B_FRAME_MS` |

灯带需 5 V 供电（ESP32-S3 的 3.3 V 不够）；DIN
接 GPIO 38，GND 共地。数量与 GPIO 可配置。

## 预期行为

烧录后灯带显示彩虹渐变图案，每 50 ms 移动一帧；
串口打印启动行。数量默认 24，改
`CONFIG_WS2812B_LED_COUNT` 后重新构建。

## 构建

```bash
cd examples/esp32s3/ws2812b
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：确认灯带彩虹图案随帧移动；若颜色错位，
检查数据顺序（G、R、B）与 GPIO。灯带可用性
未确认，硬件状态记 INCONCLUSIVE。

## 状态

构建 VERIFIED（Round 22）。硬件未烧录验证，记
INCONCLUSIVE；WS2812B 灯带可用性未确认，
未运行的验证明说未运行。
