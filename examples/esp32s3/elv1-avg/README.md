# ELV1 电报滚动平均

## 目的

本实例在 ESP32-S3 上独立实现 SML 电报的滚动平均：从 UART 识别完整电报（起始标记 `0x1B 0x1B 0x1B 0x1B 0x01` 到结束标记 `0x1B 0x1B 0x1B 0x1B 0x1A`），扫描电报中的 OBIS 代码及其整数值，对每个 OBIS 代码只保留最近 `CONFIG_AVG_WINDOW` 个样本，周期性在串口报告每个代码的滑动窗口均值与窗口状态。与 `elv1-stats` 按窗口复位聚合不同，本实例的窗口跨报告周期持续滑动，只淘汰最旧样本；它不校验 CRC、不做完整帧内 TLV 解码（见 `../elv1-frame`、`../elv1-sml`、`../elv1-tlv`、`../elv1-obis`、`../elv1-crc`、`../elv1-log`、`../elv1-rate`、`../elv1-stats`）。它不依赖厂商硬件，滚动平均核心按固定环形窗口与每代码键控表从第一性原理独立实现。

## 原理

每个 OBIS 代码对应一个条目 `eavg_entry_t`：保存 `obis[6]`、长度为 `EAVG_MAX_WINDOW`（32）的环形样本数组、写指针 `head`、窗口内样本数 `count`、全程样本数 `total` 与窗口内数值和 `sum`。`eavg_t` 以固定上限 `EAVG_MAX_OBIS`（16）保存按代码键控的条目表，`eavg_init` 把容量与窗口长度钳制到上限；容量或窗口为 0 时惰性化，`eavg_telegram` 与 `eavg_observe` 恒拒绝。`eavg_observe` 写入新样本时，若窗口未满则追加并递增 `count`，若已满则先把 `head` 处的最旧样本从 `sum` 中扣除再覆盖，随后推进 `head` 并累加新样本；新代码在表已满时只记 `overflow`。`eavg_telegram` 拒绝负时间戳与空载荷指针配非零长度，接受时累计全程电报数、字节数，再扫描并逐个 `eavg_observe` 解出的 OBIS-值对。`eavg_snapshot` 只读复制全程计数与条目，并由窗口 `sum` 与 `count` 现场算出 `mean`（截断整数除法）与 `mean_milli`（千分倍，含余数部分，符号与和一致）。报告不复位窗口，因此 `count` 上限为窗口长度，`total` 只增不减；`full` 表示 `count` 已达到窗口长度。

OBIS-值扫描由 `eavg_scan_values` 完成：逐字节查找 SML 八进制串头 `0x02 0x06` 后跟 6 字节代码，首字节大于 4 的候选不计（与 `elv1-tlv` 的可信度规则一致，独立推导）。命中后依次尝试跳过 2、1、0 个前置整数 TLV，之后若为长度 3 的列表则读标度、单位与值，否则直接读一个整数值；取第一个能留下值的解析。整数按有符号大端读取并符号扩展，长度 1 至 8 字节。命中后跳过该 8 字节，避免同一代码重复计数；返回值为实际存入输出数组的对数，因此调用方不会越界读取。`sum` 为 `int64_t`，与 `elv1-stats` 一样假定电表量程内的值在窗口长度内累加不溢出；标度与单位不参与平均，数值按原始整数平均。这是启发式扫描而非完整解码，载荷内偶然出现的同形字节序列可能被计入。

协议核心在 `main/avg.c` 中，与 ESP-IDF 解耦，时间由调用方以微秒注入，可用宿主机 `gcc` 直接编译。`main/main.c` 只做 UART 与报告胶水：`uart_task` 读 UART1，统计连续 `0x1B` 的运行长度，运行长度 ≥ 4 且下一字节为 `0x01` 时开始收集载荷（帧内 `0x1B` 运行随后续非标记字节一并计入载荷），运行长度 ≥ 4 且下一字节为 `0x1A` 时以 `esp_timer_get_time()` 调用 `eavg_telegram`；载荷超过 `CONFIG_AVG_MAX_FRAME_LEN` 时丢弃该帧。`report_task` 每 `CONFIG_AVG_REPORT_INTERVAL_S` 秒在锁内取快照但不复位，解锁后先打印一行 `avg-report` 窗口、全程计数行，再逐条打印 `avg obis=... window=... count=... total=... sum=... mean=... mean_milli=... full=...`。两任务访问平均表均以 FreeRTOS 互斥锁保护。启动时内置自检在独立的本地平均表上运行（不影响运行计数）：含标度列表的能量电报与直接整数值的功率电报确认聚合、窗口淘汰与均值、分数均值、负时间戳拒绝、表满溢出、窗口为 0 与容量为 0 的惰性化，打印 `self-test PASS` / `FAIL`。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 电表串行接口 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、OBIS 容量、窗口长度、最大帧长与报告周期可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。不需要外部器件时可直接用 USB 串口监视启动日志。

## 预期行为

启动日志应包含 `ELV1 avg ready` 行和自检结果 `self-test PASS`。随后每 5 秒周期性打印一行 `avg-report` 计数行，窗口内有解出的 OBIS 值时还会逐条打印 `avg` 行，例如 `avg obis=1-0:1.8.0*255 window=8 count=2 total=2 sum=200 mean=100 mean_milli=100000 full=0`；报告不会清空窗口，同一代码的 `count` 最多升到 `window` 后保持不变，`total` 继续累计，`sum` 与 `mean` 只反映最近 `window` 个样本。无电报时只有 `avg-report` 行且 `entries=0`。

## 构建

```sh
source ~/esp/esp-idf/export.sh
idf.py build
```

在实例目录 `examples/esp32s3/elv1-avg` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `self-test PASS` 和周期性 `avg-report` 行；向 RX 发送带起始与结束标记的合成电报（含 `0x02 0x06` OBIS 代码与整数值）后确认下一个 `avg-report` 的 `total_telegrams`、`total_samples` 与对应 `avg` 行的 `count`、`sum`、`mean` 随之变化，再发送超过窗口长度的同代码样本后确认 `count` 停在 `window` 而 `mean` 只由最近样本决定。协议核心的宿主机验证（聚合与符号扩展、窗口淘汰与均值、分数均值、负时间戳拒绝、表满溢出、窗口为 0 与容量为 0 的惰性化、容量与窗口钳制、扫描）已在开发中用 `gcc -std=c11 -Wall -Wextra -Werror` 直接编译 `avg.c` 运行通过（HOST PASS，28 个检查）。

## 状态

硬件状态：INCONCLUSIVE。未在真实 ELV1 电表上验证串行电文。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 在 ESP-IDF v5.5.6 上退出码为 0，`warning:` 出现 0 次，`elv1-avg.bin` 大小为 0x32040 字节（204864 字节）。上游核查：`huirad/pysml`（MPL-2.0，pushed 2024-03-24T08:32:58Z）仅作电报形状参照，实现为独立重写，未复制任何上游代码。
