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

### 关键参数与调优

| 参数 | 默认 | 含义 / 调优 |
| --- | --- | --- |
| `CONFIG_TCA9555_ADDR` | 32 (0x20) | A0–A2 决定地址，范围 32–39；改线后同步改值 |
| `CONFIG_TCA9555_I2C_FREQUENCY_HZ` | 100000 | 范围 10000–400000；读失败先降频排查 |
| `CONFIG_TCA9555_POLL_INTERVAL_MS` | 20 | 轮询间隔；太慢会漏过快速旋转的单步转移 |
| `CONFIG_TCA9555_REPORT_INTERVAL_MS` | 1000 | 串口报告间隔 |
| 配置口 0x06 | 0xFB | `0xFF & ~0x04`：P0/P1 输入、P2 输出，其余输入 |
| LED 翻转 | 每 10 次有效转移 | 由 `ticks % 10` 触发，写输出口 P2 位 0x04 |

### 编码器解码表

`encoder_delta` 用 4×4 查表（prev→cur）：单步
转移 +1/−1，两位同时翻转（`diff == 0x03`）
视为无效（0）。方向由查表决定，与 A/B
接线顺序一致；A/B 互换时计数方向反转。

### 故障排查

- 计数不动：确认 P0/P1 为输入（配置 0xFB）、
  编码器电源与共地；读失败会打印
  `Input port read failed`。
- 计数方向反了：互换 P0/P1 接线即可，无需
  改代码。
- LED 不翻转：LED 每 10 次有效转移才翻转，
  慢速旋转时需多转几圈才可见。
- 想要低功耗：ESP-IDF 5.5 无现成 ULP 编码器
  解码库，ULP 程序未实现；轮询解码是当前
  等价替代。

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

### 器件表

| 器件 | 角色 | 关键点 |
| --- | --- | --- |
| TCA9555 | I2C GPIO 扩展器 | 16 引脚，寄存器 0x00–0x07；本实例只用口 0 |
| 旋转编码器 | A/B 输入 | P0/P1，单步转移方向由查表决定 |
| LED | P2 输出 | 每 10 次有效转移翻转；需外接限流电阻 |

## 预期行为

烧录后串口打印 `TCA9555 ready...`，随后每 1 秒
打印 `Encoder count N, state S`。旋转编码器时
计数随方向增减，P2 LED 每 10 次转移翻转一次。
静止时计数不变。

### 预期输出示例

```text
TCA9555 ready: addr 0x20, SDA GPIO 8, SCL GPIO 9, 100000 Hz. P0/P1 encoder inputs, P2 LED
Encoder count 0, state 0
Encoder count 12, state 1
```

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

### 验证要点

- 启动行确认地址 0x20 与 I2C 引脚。
- 正转计数递增、反转递减；两步同时变化
  不计（防抖/跳变处理）。
- LED 翻转需 10 次有效转移，慢转时耐心等待。

## 状态

构建 VERIFIED（Round 13）。硬件未烧录验证，记
INCONCLUSIVE；TCA9555 模组可用性未确认，
ULP 程序未实现，未运行的验证明说未运行。
