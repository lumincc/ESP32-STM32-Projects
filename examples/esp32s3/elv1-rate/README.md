# ELV1 滑动窗口速率限制

## 目的

本实例在 ESP32-S3 上独立实现 SML 电报到达速率限制：从 UART 识别电报起始标记 `0x1B 0x1B 0x1B 0x1B 0x01`，用滑动窗口统计已接受电报的到达速率，窗口内超过上限的到达记为丢弃并拒绝，只做到达计数与限流，不校验 CRC、不解码帧内 TLV（见 `../elv1-frame`、`../elv1-sml`、`../elv1-tlv`、`../elv1-obis`、`../elv1-crc`）。它不依赖厂商硬件，限流核心按滑动窗口定义从第一性原理独立实现。

## 原理

限流窗口为 `(now - window, now]`：`record` 先按 `timestamp <= now - window` 剪除过期时间戳，再判断窗口内已接受数是否小于 `max_per_window`，达上限时拒绝并记 `dropped`，否则把本次到达时间戳写入环形历史并记 `accepted`；`total_seen` 统计所有到达尝试。`rate_per_s = in_window * 1e6 / window_us`。历史容量上限为 `RATE_LIMITER_MAX_HISTORY`（1024），`history_cap` 超过该值时按上限处理；历史满时接受新到达会挤出最旧的时间戳。

协议核心在 `main/rate_limiter.c` 中，与 ESP-IDF 解耦，时间由调用方以微秒注入（`now_us`），可用宿主机 `gcc` 直接编译。`rate_limiter_t` 保存已接受时间戳环形历史、`window_us`、`max_per_window`、`history_cap` 与 `total_seen` / `accepted` / `dropped` 计数；`rate_limiter_snapshot` 只计数不剪除（输入为 `const`），`record` 负责剪除并覆盖。`window_us`、`max_per_window` 或 `history_cap` 任一为 0 时限流器惰性化：`record` 恒返回 `false` 并只记 `dropped`。时间非单调时，`<= now - window` 的时间戳仍按过期处理，未来时间戳保留在历史中但不计入当前窗口。

`main/main.c` 只做 UART 与报告胶水：`uart_task` 读 UART1，统计连续 `0x1B` 的运行长度，运行长度 ≥ 4 且下一字节为 `0x01` 时视为一次电报到达，用 `esp_timer_get_time()` 调用 `rate_limiter_record`；`report_task` 每 `CONFIG_RATE_REPORT_INTERVAL_S` 秒打印一行 `rate window_s=... in_window=... rate_per_s=... accepted=... dropped=... total=...`。两任务访问限流器均以 FreeRTOS 互斥锁保护。启动时内置自检在独立的本地限流器上运行（不影响运行计数）：在 `t=0` 连续送入 `max + 2` 次到达，前 `max` 次接受、其余丢弃，随后推进时间越过窗口确认重新接受，并核对快照的 `in_window` 与速率，打印 `self-test PASS` / `FAIL`。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 电表串行接口 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、窗口长度、窗口上限、历史容量与报告周期可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。不需要外部器件时可直接用 USB 串口监视启动日志。

## 预期行为

启动日志应包含 `ELV1 rate ready` 行和自检结果 `self-test PASS`。随后每 5 秒周期性打印一行速率报告，例如 `rate window_s=10 in_window=0 rate_per_s=0.000 accepted=0 dropped=0 total=0`；收到起始标记后 `accepted` 与 `total` 递增，窗口内超过上限的到达使 `dropped` 递增，`in_window` 与 `rate_per_s` 反映当前窗口内的已接受到达。

## 构建

```sh
source ~/esp/esp-idf/export.sh
idf.py build
```

在实例目录 `examples/esp32s3/elv1-rate` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `self-test PASS` 和周期性速率报告；向 RX 发送带起始标记的合成字节序列后确认 `accepted` / `dropped` 与 `in_window` 随之变化。协议核心的宿主机验证（接受至上限、超限丢弃、过期重新放行、窗口边界、快照速率计算、零配置惰性化、非单调时间、历史容量挤出）已在开发中用 `gcc -std=c11 -Wall -Wextra -Werror` 直接编译 `rate_limiter.c` 运行通过（HOST PASS）。

## 状态

硬件状态：INCONCLUSIVE。未在真实 ELV1 电表上验证串行电文。构建状态：VERIFIED。`idf.py build` 退出码为 0，`warning:` 出现 0 次，`elv1-rate.bin` 大小为 0x2e0d0 字节（188624 字节）。上游核查：`huirad/pysml`（MPL-2.0）仅作电报形状参照，实现为独立重写，未复制任何上游代码。
