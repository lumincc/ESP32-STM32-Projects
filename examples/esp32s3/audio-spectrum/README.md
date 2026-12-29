# audio-spectrum — ESP32-S3

## 目的

在 ESP32-S3 上把 PDM 麦克风的音频实时做成频谱图：16 kHz 采样，经
Hann 窗与 FFT 换算为 dB 幅值后，通过 WebSocket 推给浏览器仪表盘。

## 原理

- 设备打开自己的热点（默认 `lane-esp32-spec`，信道 1），仅 AP 模式。
- 音频采集用 I2S PDM RX 的 PDM-to-PCM 路径：`i2s_channel_init_pdm_rx_mode`
  配 `I2S_PDM_RX_CLK_DEFAULT_CONFIG(16000)` 与
  `I2S_PDM_RX_SLOT_PCM_FMT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
  I2S_SLOT_MODE_MONO)`，通道取 `I2S_NUM_AUTO`（PDM 只落在 I2S_NUM_0），
  DMA 为 2 个描述符 × 512 帧（即 2 × 1024 字节）。采集任务每次读满
  `SPECTRUM_FFT_SIZE`（默认 1024）个 int16 样本，缩放到 [-1, 1) 后乘
  Hann 窗，再做 FFT，最后取前 512 个频点换算为
  `20*log10(|X[k]|)` dB（下限 -120 dB），在互斥锁下发布
  `spectrum_frame_t`（generation、timestamp_ms、bins[512]）。
- **esp-dsp 缺失**：本机 ESP-IDF 5.5.6 树里没有 `esp-dsp` 组件（无头文件、
  无 `dsps_fft2r` 符号），原始 brief 要求的 esp-dsp 路径不可用。本实例
  因此自带一个迭代 radix-2 Cooley-Tukey FFT：原地 float 复数数组、
  位反转输入、每级用 cos/sin 计算旋转因子。FFT 长度必须为 2 的幂，
  非 2 的幂配置在运行时回退到 1024 并打印警告。只上报 0..511 号频点，
  奈奎斯特频率为采样率的一半（默认 8000 Hz）。
- HTTP/WebSocket 服务用 lwIP 原始 socket 在端口 80 监听，同一端口按
  请求的 `Upgrade` 头区分：`GET /` 返回内嵌 HTML 仪表盘，`GET /ws`
  做 WebSocket 握手。`esp_websocket_client` 也不在本树内，握手与帧
  编码全部手写：`Sec-WebSocket-Accept` 用 mbedtls 的 `mbedtls_sha1`
  加自写 base64 计算；下行帧为未掩码的 FIN+opcode 0x81 帧，支持
  126/127 长度形式。同一时刻只接一个浏览器客户端；每
  `SPECTRUM_PUSH_INTERVAL_MS`（默认 250 ms）推一帧 JSON
  `{"version":1,"generation":N,"timestamp_ms":T,"sample_rate_hz":16000,
  "bins":[...512 个浮点...]}`，写失败即断开该客户端。页面用原生
  canvas 画 512 根 dB 柱状图，无外部 JS 库。

## 接线

需要一只 PDM 数字麦克风（通用 PDM 引脚，无厂商板绑定）。

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| PDM 时钟 | GPIO 42 | `SPECTRUM_PDM_CLK_GPIO` |
| PDM 数据 | GPIO 41 | `SPECTRUM_PDM_DIN_GPIO` |
| 麦克风电源 / 地 | — | 按麦克风模块供电要求接 3.3 V 与 GND |

热点 SSID 与密码默认为 `lane-esp32-spec` / `spec-demo-2026`，这是演示值
而非默认凭证；请在 `sdkconfig.defaults` 或 `menuconfig` 中改成自己的值。

## 预期行为

- 启动后串口打印 `Ready: hotspot "lane-esp32-spec" on channel 1, AP-only`，
  随后 `PDM RX: CLK 42, DIN 41, 16000 Hz, FFT 1024` 与
  `HTTP/WebSocket server listening on port 80`。
- 连接热点后打开 `http://192.168.4.1/`，仪表盘应显示 generation 与
  timestamp_ms 并以约 4 Hz 刷新频谱柱状图；靠近麦克风发声时对应频段
  的柱子升高。未知路径返回 404。

## 构建

```bash
cd examples/esp32s3/audio-spectrum
source ~/esp/esp-idf/export.sh
idf.py fullclean
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：连接热点后打开 `http://192.168.4.1/`，确认频谱随声音变化、
generation 持续递增；用 WebSocket 客户端连 `ws://192.168.4.1/ws`
确认每帧 JSON 含 512 个 bins 且 `sample_rate_hz` 为 16000。硬件行为
尚未在上板上验证。

## 状态

- 构建：已验证（ESP-IDF v5.5.6，`idf.py fullclean` 后重建，退出码 0，
  0 个 `warning:`，`audio-spectrum.bin` 为 0xbd730 字节即 775920 字节）。
- 硬件行为：INCONCLUSIVE。未烧录、未上板观察，未运行硬件验证。
