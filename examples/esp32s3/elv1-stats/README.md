# ELV1 电报统计聚合

## 目的

本实例在 ESP32-S3 上独立实现 SML 电报统计聚合：从 UART 识别完整电报（起始标记 `0x1B 0x1B 0x1B 0x1B 0x01` 到结束标记 `0x1B 0x1B 0x1B 0x1B 0x1A`），扫描电报中的 OBIS 代码及其整数值，按 OBIS 代码聚合计数、数值和、最小值与最大值，周期性在串口报告一个窗口内的统计并复位窗口，只做聚合统计，不校验 CRC、不做完整帧内 TLV 解码（见 `../elv1-frame`、`../elv1-sml`、`../elv1-tlv`、`../elv1-obis`、`../elv1-crc`、`../elv1-log`、`../elv1-rate`）。它不依赖厂商硬件，统计核心按固定表与窗口定义从第一性原理独立实现。

## 原理

统计条目 `estats_obis_t` 保存 OBIS 代码 `obis[6]`、窗口内观测次数 `count`、数值和 `sum`、最小值 `min` 与最大值 `max`。`estats_t` 以固定上限 `ESTATS_MAX_OBIS`（32）保存按代码键控的条目表，`estats_init` 把容量钳制到该上限；容量为 0 时统计惰性化，`estats_telegram` 与 `estats_observe` 恒拒绝并只记 `rejected`。`estats_telegram` 拒绝负时间戳与空载荷指针配非零长度，接受时累计窗口与全程的电报数和字节数，再扫描并逐个 `estats_observe` 解出的 OBIS-值对；新代码在表已满时只记 `overflow`，不写入。`estats_snapshot` 只读复制窗口计数、全程计数与条目表，`estats_reset_window` 清空窗口计数与条目表并保留全程计数。

OBIS-值扫描由 `estats_scan_values` 完成：逐字节查找 SML 八进制串头 `0x02 0x06` 后跟 6 字节代码，首字节大于 4 的候选不计（与 `elv1-tlv` 的可信度规则一致，独立推导）。命中后按 SML 列表条目顺序尝试解析：依次尝试跳过 2、1、0 个前置整数 TLV，之后若为长度 3 的列表则读标度、单位与值，否则直接读一个整数值；取第一个能留下值的解析。整数按有符号大端读取并符号扩展，长度 1 至 8 字节。命中后跳过该 8 字节，避免同一代码重复计数。这是启发式扫描而非完整解码，载荷内偶然出现的同形字节序列可能被计入；标度与单位不参与统计，数值按原始整数聚合。

协议核心在 `main/stats.c` 中，与 ESP-IDF 解耦，时间由调用方以微秒注入，可用宿主机 `gcc` 直接编译。`main/main.c` 只做 UART 与报告胶水：`uart_task` 读 UART1，统计连续 `0x1B` 的运行长度，运行长度 ≥ 4 且下一字节为 `0x01` 时开始收集载荷（帧内 `0x1B` 运行随后续非标记字节一并计入载荷），运行长度 ≥ 4 且下一字节为 `0x1A` 时以 `esp_timer_get_time()` 调用 `estats_telegram`；载荷超过 `CONFIG_STATS_MAX_FRAME_LEN` 时丢弃该帧。`report_task` 每 `CONFIG_STATS_REPORT_INTERVAL_S` 秒在锁内取快照并复位窗口，解锁后先打印一行 `stats-report` 窗口与全程计数行，再逐条打印 `stats obis=... count=... sum=... min=... max=...`。两任务访问统计表均以 FreeRTOS 互斥锁保护。启动时内置自检在独立的本地统计上运行（不影响运行计数）：含标度列表的能量电报与直接整数值的功率电报确认聚合、符号扩展、负时间戳拒绝、表满溢出、窗口复位与惰性容量，打印 `self-test PASS` / `FAIL`。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 电表串行接口 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、OBIS 容量、最大帧长与报告周期可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。不需要外部器件时可直接用 USB 串口监视启动日志。

## 预期行为

启动日志应包含 `ELV1 stats ready` 行和自检结果 `self-test PASS`。随后每 5 秒周期性打印一行 `stats-report` 计数行，窗口内有解出的 OBIS 值时还会逐条打印 `stats` 行，例如 `stats obis=1-0:1.8.0*255 count=2 sum=200 min=100 max=100`；窗口复位后 `window_*` 计数归零，`total_*` 计数继续累计；无电报时窗口计数全为 0 且无 `stats` 行。

## 构建

```sh
source ~/esp/esp-idf/export.sh
idf.py build
```

在实例目录 `examples/esp32s3/elv1-stats` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `self-test PASS` 和周期性 `stats-report` 行；向 RX 发送带起始与结束标记的合成电报（含 `0x02 0x06` OBIS 代码与整数值）后确认下一个 `stats-report` 的 `window_telegrams`、`window_obis` 与对应 `stats` 行的 `count`、`sum`、`min`、`max` 随之变化。协议核心的宿主机验证（聚合与符号扩展、窗口字节数、负时间戳拒绝、表满溢出、窗口复位保留全程计数、惰性容量、扫描与容量钳制）已在开发中用 `gcc -std=c11 -Wall -Wextra -Werror` 直接编译 `stats.c` 运行通过（HOST PASS）。

## 状态

硬件状态：INCONCLUSIVE。未在真实 ELV1 电表上验证串行电文。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 在 ESP-IDF v5.5.6 上退出码为 0，`warning:` 出现 0 次，`elv1-stats.bin` 大小为 0x31DF0 字节（204272 字节）。上游核查：`huirad/pysml`（MPL-2.0，pushed 2024-03-24T08:32:58Z）仅作电报形状参照，实现为独立重写，未复制任何上游代码。
