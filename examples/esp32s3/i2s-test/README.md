# i2s-test — ESP32-S3

## 目的

演示 I2S 全双工收发，并以 DOUT 短接 DIN 做 10 秒自验证。

## 原理

使用 `esp_driver_i2s` 的 STD 模式：一个主模式通道对
（`I2S_NUM_AUTO`），TX 与 RX 共用同一控制器，BCLK 与
WS 共享。采样率默认 16000 Hz、16 bit、单声道、MSB。
启动先写测试图案到 TX，再读 RX，统计首样本匹配帧数；
10 秒后继续循环读写并打印。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| I2S BCLK | GPIO 5 | `CONFIG_I2S_TEST_BCLK_GPIO` |
| I2S WS | GPIO 6 | `CONFIG_I2S_TEST_WS_GPIO` |
| I2S DOUT | GPIO 7 | `CONFIG_I2S_TEST_DOUT_GPIO` |
| I2S DIN | GPIO 17 | `CONFIG_I2S_TEST_DIN_GPIO` |

自验证需要把 DOUT 与 DIN 短接。采样率默认 16000 Hz，
自验证时长默认 10000 ms。

## 预期行为

烧录后串口打印配置，随后打印 `Self-test: N/N frames
matched`；若短接正确，匹配数应大于 0。

## 构建

```bash
cd examples/esp32s3/i2s-test
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：把 DOUT 与 DIN 短接，确认自验证匹配数大于 0；
拆开短接后读数应随外部信号变化。

## 状态

构建 VERIFIED（Round 9）。硬件自验证未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
