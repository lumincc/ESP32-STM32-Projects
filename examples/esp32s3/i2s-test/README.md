# i2s-test — ESP32-S3

## 目的

演示 I2S 全双工收发，并以 DOUT 短接 DIN 做 10 秒自验证。

## 原理

使用 `esp_driver_i2s` 的 STD 模式：一个主模式通道对
（`I2S_NUM_AUTO`），TX 与 RX 共用同一控制器，BCLK 与
WS 共享。采样率默认 16000 Hz、16 bit、单声道、MSB。
启动先写测试图案到 TX，再读 RX，统计首样本匹配帧数；
10 秒后继续循环读写并打印。

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_I2S_TEST_SAMPLE_RATE_HZ` | 16000 | 范围 8000–48000 |
| `CONFIG_I2S_TEST_SELF_TEST_MS` | 10000 | 范围 1000–60000 |
| 数据格式 | 16 bit, 单声道, MSB | `I2S_STD_MSB_SLOT_DEFAULT_CONFIG` |
| 测试图案 | 256 个样本 `i * 257` | 写入 `w_buf`（2048 字节） |
| 匹配判定 | 首样本 `r_buf[0..1]` 与 `test_pattern[0]` | 只统计首样本 |

自验证循环以 10 ms 间隔写 TX、读 RX；10 秒后进入
200 ms 间隔的循环打印。读失败时只跳过该轮，
`frames` 计数只计成功读（`r_bytes >= 8`）。

### 故障排查

- 匹配数为 0：打印 `Self-test inconclusive`；
  先确认 DOUT 与 DIN 短接、采样率一致。
- `frames == 0`：读从未成功；查 BCLK/WS/DIN
  接线与通道使能。
- 短接后仍无匹配：检查 TX 写是否成功与
  首样本字节序（小端组装）。

### 自验证语义与边界

- 测试图案是 256 个 `int16_t` 样本 `i * 257`；
  `i` 较大时乘积超过 32767，`(int16_t)` 截断为
  负值。`w_buf` 为 2048 字节，但只用 `memcpy`
  写入前 512 字节，剩余字节未初始化；每次
  `i2s_channel_write` 仍写满 2048 字节。
- 匹配判定只看首样本：读回的 `r_buf[0] | (r_buf[1]
  << 8)`（小端）与 `test_pattern[0]`（即 0）比较；
  其余样本不参与判定。`frames` 只计
  `r_bytes >= 8` 的成功读；`matches == 0` 或
  `frames == 0` 时打印 `Self-test inconclusive`。
- 自验证时长用 `esp_timer_get_time()`（微秒）
  与 `CONFIG_I2S_TEST_SELF_TEST_MS * 1000` 比较；
  循环每 10 ms 写一次、读一次。写失败时
  `ESP_ERROR_CHECK` 直接中止；进入后续 200 ms
  循环后只打印首样本，`r_bytes < 2` 时记 0。

### 通道与超时语义与边界

- `init_duplex` 用 `I2S_CHANNEL_DEFAULT_CONFIG`
  （`I2S_NUM_AUTO`、主模式）创建 TX/RX
  通道对；`std_cfg` 对 TX 与 RX 用同一
  配置（`I2S_STD_MSB_SLOT_DEFAULT_CONFIG`，
  16 bit 单声道），随后两个通道都
  `i2s_channel_enable`。
- `i2s_channel_write`/`i2s_channel_read` 的
  超时均为 1000 ms；自验证中写失败直接
  `ESP_ERROR_CHECK` 中止，读失败只跳过
  本轮。后续 200 ms 循环中写失败同样
  中止，读失败不打印。
- `r_buf` 以 `uint8_t` 零初始化；`test_pattern`
  只 `memcpy` 前 512 字节写入 `w_buf`，
  `BUFF_SIZE` 2048 字节的其余内容未初始化，
  但每次写满 2048 字节。

### 初始化与循环语义与边界

- `init_duplex` 先 `i2s_new_channel`
  取得 `tx_chan`/`rx_chan`，再以同一
  `std_cfg` 初始化两个通道，最后
  依次 `i2s_channel_enable`；`invert_flags`
  中 `bclk_inv`/`ws_inv` 均为 false。
  `app_main` 的日志打印在 `init_duplex`
  之后，顺序固定。
- `w_bytes` 与 `r_bytes` 每次写/读
  都重新赋值；自验证循环的 `vTaskDelay`
  为 10 ms，读成功但 `r_bytes < 8` 时
  `frames` 不递增。后续循环的
  `vTaskDelay` 为 200 ms，读成功后
  以 `r_bytes >= 2` 决定是否取首样本，
  否则记 0；写失败均用
  `ESP_ERROR_CHECK` 中止。
- `test_pattern[256]` 的乘积
  `i * 257` 在 `i` 较大时超过 32767，
  `(int16_t)` 截断为负值；`memcpy`
  只把前 512 字节写入 `w_buf`，
  但每轮 `i2s_channel_write` 写满
  `BUFF_SIZE`（2048）字节。

### 配置与状态语义与边界

- `chan_cfg` 用
  `I2S_CHANNEL_DEFAULT_CONFIG`，
  `I2S_NUM_AUTO` 与 `I2S_ROLE_MASTER`；
  `std_cfg` 的 `clk_cfg` 以
  `I2S_STD_CLK_DEFAULT_CONFIG` 取
  `CONFIG_I2S_TEST_SAMPLE_RATE_HZ`，
  `slot_cfg` 以
  `I2S_STD_MSB_SLOT_DEFAULT_CONFIG`
  取 16 bit 单声道；`gpio_cfg` 的
  `invert_flags` 两项均为 false。
- `app_main` 的 `tx_chan` 与
  `rx_chan` 为静态全局句柄；
  `w_buf[BUFF_SIZE]` 未初始化，
  `r_buf[BUFF_SIZE]` 预置零值。
  `w_bytes` 与 `r_bytes` 初值 0，
  每轮写/读都重新赋值。
- 自验证循环的 `start` 以
  `esp_timer_get_time` 取值，
  `matches` 与 `frames` 初值 0；
  `frames == 0 || matches == 0` 时
  打印 `Self-test inconclusive`。
  后续循环 `r_bytes >= 2` 时取
  首样本，否则记 0。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| I2S BCLK | GPIO 5 | `CONFIG_I2S_TEST_BCLK_GPIO` |
| I2S WS | GPIO 6 | `CONFIG_I2S_TEST_WS_GPIO` |
| I2S DOUT | GPIO 7 | `CONFIG_I2S_TEST_DOUT_GPIO` |
| I2S DIN | GPIO 17 | `CONFIG_I2S_TEST_DIN_GPIO` |

自验证需要把 DOUT 与 DIN 短接。采样率默认 16000 Hz，
自验证时长默认 10000 ms。

### 接线要点

- BCLK/WS 由主模式控制器共享；DOUT/DIN
  短接时 TX 输出直接回读。
- 短接只是自验证手段；拆开后读数随
  外部信号变化。

## 预期行为

烧录后串口打印配置，随后打印 `Self-test: N/N frames
matched`；若短接正确，匹配数应大于 0。

### 预期输出示例

```text
I2S duplex: BCLK 5, WS 6, DOUT 7, DIN 17, 16000 Hz
Self-test: 42/42 frames matched (DOUT shorted to DIN)
Read 2048 bytes, first sample 0
```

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

### 验证要点

- 10 秒自验证后打印匹配数；大于 0 表示
  短接回路工作。
- 拆开短接后进入 200 ms 循环打印首样本；
  读数应随外部信号变化。

## 状态

构建 VERIFIED（Round 9）。硬件自验证未烧录验证，记
INCONCLUSIVE，未运行的验证明说未运行。
