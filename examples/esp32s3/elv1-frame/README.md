# ELV1 帧边界检测

## 目的

本实例在 ESP32-S3 上独立实现 SML 帧边界检测：从 UART 读取字节，识别帧起始标记 `0x1B 0x1B 0x1B 0x1B 0x01` 与帧结束标记 `0x1B 0x1B 0x1B 0x1B 0x1A`，报告每帧边界与长度，只做边界判定，不校验 CRC、不解码帧内 TLV（见 `../elv1-sml`、`../elv1-tlv`、`../elv1-obis`、`../elv1-crc`）。它不依赖厂商硬件，检测核心按标记定义从第一性原理独立实现。

## 原理

帧由两个 5 字节标记界定：起始标记为 `0x1B` × 4 后跟 `0x01`，结束标记为 `0x1B` × 4 后跟 `0x1A`。`length` 指两个标记之间的有效载荷字节数，不含标记本身。`ok` 仅当结束标记出现且 `length > 0` 时为真；长度为 0 的帧记 `empty_frames` 并以 `FAIL` 报告。

协议核心在 `main/frame_detect.c` 中，与 ESP-IDF 解耦，可用宿主机 `gcc` 直接编译。`frame_detect_t` 用状态机 `FRAME_WAIT_START` → `FRAME_IN_FRAME` 解析字节流：等待起始时统计连续 `0x1B` 的运行长度，首个非 `0x1B` 字节且运行长度 ≥ 4 且该字节为 `0x01` 时进入帧内；运行长度超过 4 也能对齐。帧内同样统计 `0x1B` 运行：运行长度 ≥ 4 且下一字节为 `0x1A` 时交付一帧；下一字节为 `0x01` 时记上一帧 `missing_end` 并以新起始重新同步；其他字节时运行字节与该字节计入长度（载荷内含 `0x1B` 运行不会误判为结束）。长度超过 `CONFIG_FRAME_MAX_FRAME_LEN` 记 `overlong` 并丢弃该帧回到等待起始。等待起始时未构成起始标记的字节记 `garbage_bytes`。完成帧经 `frame_detect_cb_t` 交付 `frame_detect_result_t`（长度、`ok`），`frame_detect_stats` 返回累计计数。

`main/main.c` 只做 UART 与报告胶水：`uart_task` 读 UART1 并逐字节喂给检测器，帧回调打印一行 `frame len=... OK/FAIL`；`report_task` 每 `CONFIG_FRAME_REPORT_INTERVAL_S` 秒打印一次 `frames_ok`、`frames_bad`、`missing_end`、`empty_frames`、`overlong`、`garbage_bytes`、`bytes_seen` 与 `last_report_us`。启动时内置自检在独立的本地检测器上运行（不影响运行计数）：垃圾字节后合法帧、空帧、缺结束标记重同步、载荷内含 `0x1B` 运行、超长帧、孤立结束标记后重同步，打印 `self-test PASS` / `FAIL`。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 电表串行接口 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、最大帧长与报告周期可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。不需要外部器件时可直接用 USB 串口监视启动日志。

## 预期行为

启动日志应包含 `ELV1 frame ready` 行和自检结果 `self-test PASS`。随后周期性打印计数报告。收到完整帧后，每帧打印一行，例如 `frame len=3 OK`；空帧打印 `frame len=0 FAIL`。缺结束标记与超长帧不打印帧行，只反映在周期性计数中。

## 构建

```sh
source ~/esp/esp-idf/export.sh
idf.py build
```

在实例目录 `examples/esp32s3/elv1-frame` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `self-test PASS` 和周期性计数报告；向 RX 发送带起始与结束标记的合成帧后确认帧行与统计变化。协议核心的宿主机验证（垃圾字节后合法帧、空帧、缺结束标记、载荷内含 `0x1B` 运行、超长帧、孤立结束标记重同步）已在开发中用 `gcc -std=c11 -Wall -Wextra -Werror` 直接编译 `frame_detect.c` 运行通过（HOST PASS）。

## 状态

硬件状态：INCONCLUSIVE。未在真实 ELV1 电表上验证串行电文。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 退出码为 0，`warning:` 出现 0 次，`elv1-frame.bin` 大小为 0x2e130 字节（188720 字节）。上游核查：`huirad/pysml`（MPL-2.0，pushed 2024-03-24）仅作帧形状参照，实现为独立重写，未复制任何上游代码。
