# tca9555 — ESP32-S3

## 目的

演示 TCA9555 I2C GPIO 扩展器扩展的旋转编码器
输入与 LED 输出，并说明 ULP 解码的复核结论。

## 原理

本实例用 I2C master（`CONFIG_TCA9555_I2C_FREQUENCY_HZ`
默认 100000 Hz）访问 TCA9555（地址默认 0x20，
`CONFIG_TCA9555_ADDR`）。`reg_write`/`reg_read` 按
寄存器指针访问：0x00 输入口 0、0x02 输出口 0、
0x04 极性口 0、0x06 配置口 0。启动时写极性 0x00、
输出 0x00、配置 0xFB（P0/P1 输入、P2 输出，
其余输入）。主循环以
`CONFIG_TCA9555_POLL_INTERVAL_MS`（默认 20 ms）
读输入口 0 的低 2 位作编码器 A/B 状态，用
`encoder_delta` 查表区分正反方向并累计计数；
每 10 次有效转移翻转 P2 LED。每
`CONFIG_TCA9555_REPORT_INTERVAL_MS`（默认 1000 ms）
打印计数与状态。复核结论：ESP32-S3 有 RISC-V
ULP coprocessor（ESP-IDF `ULP_COPROC_TYPE_RISCV`），
但 ESP-IDF 5.5 没有现成 ULP 编码器解码库，
本实例用轮询解码作为等价替代；ULP 程序
（`.ulp` 汇编与唤醒路径）未实现。独立实现重写，
参考 MIT 的 `cbaurtx/esp-idf-TCA9555`（IDF 5.1）。

## 接线

| 信号 | 默认引脚 | 可配置项 |
| --- | --- | --- |
| I2C SDA | GPIO 8 | `CONFIG_TCA9555_SDA_GPIO` |
| I2C SCL | GPIO 9 | `CONFIG_TCA9555_SCL_GPIO` |
| TCA9555 VCC | 3.3 V | — |
| TCA9555 GND | GND | — |
| 编码器 A | P0 | — |
| 编码器 B | P1 | — |
| LED | P2 | — |

TCA9555 地址由 A0–A2 决定，默认 0x20；模组可用性
未确认。

## 预期行为

烧录后串口打印 `TCA9555 ready...`，随后每 1 秒
打印 `Encoder count N, state S`。旋转编码器时
计数随方向增减，P2 LED 每 10 次转移翻转一次。
静止时计数不变。

## 构建

```bash
cd examples/esp32s3/tca9555
source ~/esp/esp-idf/export.sh
idf.py build
```

目标为 `esp32s3`，已写在 `sdkconfig.defaults`。

## 烧录与验证

烧录与复位由操作者执行：

```bash
idf.py flash monitor
```

验证：正反旋转确认计数增减方向与 LED 翻转；
若编码器 A/B 接反，计数方向反转，互换 P0/P1
接线即可。

## 状态

构建 VERIFIED（Round 13）。硬件未烧录验证，记
INCONCLUSIVE；TCA9555 模组可用性未确认，
ULP 程序未实现，未运行的验证明说未运行。
