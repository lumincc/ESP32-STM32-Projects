# ELV1 电报事件日志

## 目的

本实例在 ESP32-S3 上独立实现 SML 电报事件日志：从 UART 识别完整电报（起始标记 `0x1B 0x1B 0x1B 0x1B 0x01` 到结束标记 `0x1B 0x1B 0x1B 0x1B 0x1A`），把每次到达的时间戳、载荷长度与 OBIS 摘要写入环形缓冲区，周期性在串口报告计数与最新条目，只做到达记录与摘要，不校验 CRC、不解码帧内 TLV 值（见 `../elv1-frame`、`../elv1-sml`、`../elv1-tlv`、`../elv1-obis`、`../elv1-crc`、`../elv1-rate`）。它不依赖厂商硬件，日志核心按环形缓冲区定义从第一性原理独立实现。

## 原理

日志条目 `elog_entry_t` 保存序号 `seq`、到达时间戳 `timestamp_us`、载荷字节数 `byte_len`、首个 OBIS 代码 `obis[6]`、是否有 OBIS 的 `has_obis` 与电报内 OBIS 出现次数 `obis_count`。`elog_t` 以固定上限 `ELOG_MAX_CAPACITY`（256）保存环形条目，`elog_init` 把容量钳制到该上限；容量为 0 时日志惰性化，`elog_append` 恒拒绝并只记 `rejected`。`elog_append` 拒绝负时间戳与空载荷指针配非零长度，接受时把序号记为 `total + 1`，写满后覆盖最旧条目并记 `overwritten`；`total` 统计接受的到达，`obis_seen` 累计所有条目的 `obis_count`。`elog_snapshot` 只读计数并报告最新条目的序号与时间戳，`elog_get_latest` 按 0 为最新、依次递减的下标取条目。

OBIS 摘要由 `elog_scan_obis` 扫描：逐字节查找 SML 八进制串头 `0x02 0x06` 后跟 6 字节代码，首字节大于 4 的候选不计（与 `elv1-tlv` 的可信度规则一致，独立推导）。命中后跳过该 8 字节，避免同一代码重复计数；首个命中写入 `first_obis`。这是摘要启发式而非完整解码，载荷内偶然出现的同形字节序列可能被计入；值、标度与单位不在本实例解码范围内。

协议核心在 `main/elog.c` 中，与 ESP-IDF 解耦，时间由调用方以微秒注入，可用宿主机 `gcc` 直接编译。`main/main.c` 只做 UART 与报告胶水：`uart_task` 读 UART1，统计连续 `0x1B` 的运行长度，运行长度 ≥ 4 且下一字节为 `0x01` 时开始收集载荷（帧内 `0x1B` 运行随后续非标记字节一并计入载荷），运行长度 ≥ 4 且下一字节为 `0x1A` 时以 `esp_timer_get_time()` 调用 `elog_append`；载荷超过 `CONFIG_LOG_MAX_FRAME_LEN` 时丢弃该帧。`report_task` 每 `CONFIG_LOG_REPORT_INTERVAL_S` 秒先打印一行 `log-report total=... stored=... overwritten=... rejected=... obis=... last_seq=... last_ts_us=...`，再按最新优先打印至多 `CONFIG_LOG_REPORT_LATEST` 条 `log seq=... ts_us=... len=... obis=... obis_count=...`（无 OBIS 时 `obis=none`）。两任务访问日志均以 FreeRTOS 互斥锁保护，报告先在锁内复制快照与条目再解锁打印。启动时内置自检在独立的本地日志上运行（不影响运行计数）：容量 2 写入三条（含双 OBIS、普通载荷）确认覆盖、最新顺序与快照计数，负时间戳拒绝与惰性容量复核，打印 `self-test PASS` / `FAIL`。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 电表串行接口 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、环形容量、最大帧长、报告周期与每次报告的最新条目数可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。不需要外部器件时可直接用 USB 串口监视启动日志。

## 预期行为

启动日志应包含 `ELV1 log ready` 行和自检结果 `self-test PASS`。随后每 5 秒周期性打印一行 `log-report` 计数行，收到完整电报后还会打印至多 5 条最新 `log` 行，例如 `log seq=1 ts_us=123456 len=16 obis=1-0:1.8.0*255 obis_count=1`；环形写满后 `overwritten` 递增，`stored` 保持容量上限；无 OBIS 的载荷打印 `obis=none obis_count=0`。

## 构建

```sh
source ~/esp/esp-idf/export.sh
idf.py build
```

在实例目录 `examples/esp32s3/elv1-log` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `self-test PASS` 和周期性 `log-report` 行；向 RX 发送带起始与结束标记的合成电报（含 `0x02 0x06` OBIS 代码）后确认 `total`、`obis` 与最新 `log` 行随之变化。协议核心的宿主机验证（环形覆盖与最新顺序、快照计数、负时间戳拒绝、空载荷指针、容量钳制与惰性化、OBIS 扫描与首字节过滤）已在开发中用 `gcc -std=c11 -Wall -Wextra -Werror` 直接编译 `elog.c` 运行通过（HOST PASS）。

## 状态

硬件状态：INCONCLUSIVE。未在真实 ELV1 电表上验证串行电文。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 在 ESP-IDF v5.5.6 上退出码为 0，`warning:` 出现 0 次，`elv1-log.bin` 大小为 0x31960 字节（203104 字节）。上游核查：`huirad/pysml`（MPL-2.0，pushed 2024-03-24T08:32:58Z）仅作电报形状参照，实现为独立重写，未复制任何上游代码。
