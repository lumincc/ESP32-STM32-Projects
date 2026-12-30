# ELV1 电报峰值跟踪

## 目的

本实例在 ESP32-S3 上独立实现 SML 电报的峰值跟踪：从 UART 识别完整电报（起始标记 `0x1B 0x1B 0x1B 0x1B 0x01` 到结束标记 `0x1B 0x1B 0x1B 0x1B 0x1A`），扫描电报中的 OBIS 代码及其整数值，对每个 OBIS 代码只保留见过的最大值及其首次出现的时间戳，周期性在串口报告每个代码的峰值与峰值时刻。与 `elv1-avg` 保留滑动窗口均值、`elv1-stats` 按窗口复位聚合不同，本实例的峰值跨报告周期持续保留，只有严格更大的新值才替换峰值与时间戳；它不校验 CRC、不做完整帧内 TLV 解码（见 `../elv1-frame`、`../elv1-sml`、`../elv1-tlv`、`../elv1-obis`、`../elv1-crc`、`../elv1-log`、`../elv1-rate`、`../elv1-stats`、`../elv1-avg`）。它不依赖厂商硬件，峰值核心按固定表与每代码键控从第一性原理独立实现。

## 原理

每个 OBIS 代码对应一个条目 `epk_entry_t`：保存 `obis[6]`、峰值 `peak_value`、峰值首次出现的时间戳 `peak_timestamp_us`（微秒，`esp_timer_get_time()`）、样本总数 `samples` 与等于当前峰值的命中次数 `peak_hits`。`epk_t` 以固定上限 `EPK_MAX_OBIS`（16）保存按代码键控的条目表，`epk_init` 把容量钳制到上限；容量为 0 时惰性化，`epk_telegram` 与 `epk_observe` 恒拒绝并记 `rejected`。`epk_observe` 拒绝负时间戳（记 `rejected`）与全零 OBIS 代码（记 `bad_obis`）；首个样本直接成为峰值，严格更大的值替换峰值与时间戳并把 `peak_hits` 重置为 1，等于峰值的值只递增 `peak_hits` 并保留最早的时间戳，较小的值只增加 `samples`。因此当某代码的样本全为负值时，峰值是其中最大的负数（例如 `-56` 高于 `-100`）。新代码在表已满时只记 `overflow`。`epk_telegram` 拒绝负时间戳与空载荷指针配非零长度，接受时累计全程电报数、字节数，再扫描并逐个 `epk_observe` 解出的 OBIS-值对（同一电报内各对共用该电报的时间戳）。`epk_snapshot` 只读复制全程计数与条目。报告不复位峰值，因此 `peak` 与 `peak_timestamp_us` 只随更大幅值单调更新。

OBIS-值扫描由 `epk_scan_values` 完成：逐字节查找 SML 八进制串头 `0x02 0x06` 后跟 6 字节代码，首字节大于 4 的候选不计（与 `elv1-tlv` 的可信度规则一致，独立推导）。命中后依次尝试跳过 2、1、0 个前置整数 TLV，之后若为长度 3 的列表则读标度、单位与值，否则直接读一个整数值；取第一个能留下值的解析。整数按有符号大端读取并符号扩展，长度 1 至 8 字节。命中后跳过该 8 字节，避免同一代码重复计数；返回值为实际存入输出数组的对数，因此调用方不会越界读取。标度与单位不参与峰值比较，数值按原始整数比较。这是启发式扫描而非完整解码，载荷内偶然出现的同形字节序列可能被计入。

协议核心在 `main/peak.c` 中，与 ESP-IDF 解耦，时间由调用方以微秒注入，可用宿主机 `gcc` 直接编译。`main/main.c` 只做 UART 与报告胶水：`uart_task` 读 UART1，统计连续 `0x1B` 的运行长度，运行长度 ≥ 4 且下一字节为 `0x01` 时开始收集载荷（帧内 `0x1B` 运行随后续非标记字节一并计入载荷），运行长度 ≥ 4 且下一字节为 `0x1A` 时以 `esp_timer_get_time()` 调用 `epk_telegram`；载荷超过 `CONFIG_PEAK_MAX_FRAME_LEN` 时丢弃该帧。`report_task` 每 `CONFIG_PEAK_REPORT_INTERVAL_S` 秒在锁内取快照但不复位，解锁后先打印一行 `peak-report` 全程计数行，再逐条打印 `peak obis=... peak=... peak_timestamp_us=... samples=... peak_hits=...`。两任务访问峰值表均以 FreeRTOS 互斥锁保护。启动时内置自检在独立的本地峰值表上运行（不影响运行计数）：含标度列表的能量电报与直接整数值的功率电报确认峰值与时间戳、等值保留最早时间戳、负时间戳拒绝、全零 OBIS 拒绝、负值峰值、表满溢出、容量为 0 的惰性化，打印 `self-test PASS` / `FAIL`。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 电表串行接口 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、OBIS 容量、最大帧长与报告周期可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。不需要外部器件时可直接用 USB 串口监视启动日志。

## 预期行为

启动日志应包含 `ELV1 peak ready` 行和自检结果 `self-test PASS`。随后每 5 秒周期性打印一行 `peak-report` 计数行，收到了带可解 OBIS 值的电报时还会逐条打印 `peak` 行，例如 `peak obis=1-0:1.8.0*255 peak=100 peak_timestamp_us=1000 samples=2 peak_hits=2`；报告不会清空峰值，同一代码的 `peak` 只在出现严格更大的值时变化，`peak_timestamp_us` 始终是该峰值首次出现的时间。无电报时只有 `peak-report` 行且 `entries=0`。

## 构建

```sh
source ~/esp/esp-idf/export.sh
idf.py build
```

在实例目录 `examples/esp32s3/elv1-peak` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `self-test PASS` 和周期性 `peak-report` 行；向 RX 发送带起始与结束标记的合成电报（含 `0x02 0x06` OBIS 代码与整数值）后确认下一个 `peak-report` 的 `total_telegrams`、`total_samples` 与对应 `peak` 行的 `peak`、`peak_timestamp_us` 随之出现，再发送同代码更大的值后确认 `peak` 与 `peak_timestamp_us` 更新、发送更小的值后确认峰值不变。协议核心的宿主机验证（峰值与时间戳、等值保留最早时间戳、负值峰值、负时间戳拒绝、全零 OBIS 拒绝、表满溢出、容量为 0 的惰性化、容量钳制、扫描）已在开发中用 `gcc -std=c11 -Wall -Wextra -Werror` 直接编译 `peak.c` 运行通过（HOST PASS，26 个检查）。

## 状态

硬件状态：INCONCLUSIVE。未在真实 ELV1 电表上验证串行电文。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 在 ESP-IDF v5.5.6 上退出码为 0，`warning:` 出现 0 次，`elv1-peak.bin` 大小为 0x31ed0 字节（204496 字节）。上游核查：`huirad/pysml`（MPL-2.0，pushed 2024-03-24T08:32:58Z）仅作电报形状参照，实现为独立重写，未复制任何上游代码。
