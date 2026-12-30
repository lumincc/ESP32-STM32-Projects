# ELV1 TLV 记录遍历

## 目的

本实例在 ESP32-S3 上独立实现 SML TLV（Type-Length-Value）记录遍历层：从 UART 读取字节，逐条解析 TLV 头，提取值列表条目中的 OBIS 寄存器值，并周期性打印遍历统计。它不处理 SML 帧封装与 CRC（见 `../elv1-sml`），也不依赖厂商硬件，TLV 核心按规范从第一性原理独立实现。

## 原理

TLV 头的高 2 位为类型：0 为列表/八位组串，1 为整数，2 为布尔，3 为保留无效类型；低 6 位为长度，值为 `0x3F` 时随后是扩展长度，每字节取低 6 位求和、延续位 `0x40` 置位表示还有后续字节，总和上限 `0xFFFF`。整数长度为 0 或大于 8、布尔长度不为 1、扩展长度溢出均记为长度错误；头或载荷越过缓冲区末尾记为截断。

协议核心在 `main/tlv.c` 中，与 ESP-IDF 解耦，可用宿主机 `gcc` 直接编译。`tlv_cursor_t` 持有缓冲区与当前位置；`tlv_read_header` / `tlv_peek_header` 解析头并记录 `header_len`，`tlv_read_int` 按大端读入并符号扩展，`tlv_read_octet`、`tlv_skip` 消费载荷。`tlv_walk_buffer` 只遍历顶层记录并经 `tlv_record_cb_t` 交付，坏类型或坏长度时计入统计、跳过一字节继续扫描，截断时停止并返回 `TLV_TRUNCATED`。`tlv_extract_obis` 遍历值列表条目：可选的列表头（类型 0，计数 2..5），随后是恰好 6 字节的八位组串 OBIS（A 字节 `obis[0]` 不得大于 4），再跟 0 至 2 个可选整数，最后是长度为 3 的列表（缩放整数、单位整数、整数或八位组串值）或裸整数/八位组串值；缩放范围限制在 -6..6，合法条目经 `tlv_obis_cb_t` 交付并计入 `obis_seen`，坏条目计入统计并从条目起点跳过一字节重新扫描。

`main/main.c` 只做 UART 与报告胶水：`uart_task` 把 UART1 字节追加到静态累积缓冲区（默认 2048 字节），随后调用 `tlv_extract_obis`；按返回的 `consumed` 前缀移出已处理字节，截断时保留未消费尾部等待后续字节，尾部占满缓冲区时丢弃最旧一字节再重试一次。`print_obis` 把回调值格式化为 `OBIS a-b:c.d.e*f` 行（正缩放放大、负缩放输出小数、单位查表 27..37、八位组串值输出十六进制），`report_task` 每 `CONFIG_TLV_REPORT_INTERVAL_S` 秒打印一次统计与时间戳。启动时内置自检在内存中构造一条合成条目（OBIS `1-0:1.8.0*255`，值 12345，缩放 -1，单位 30 Wh），并检查截断的扩展长度与 A 字节为 9 的坏 OBIS，打印 `self-test PASS` / `FAIL`。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 电表串行接口 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、缓冲区长度与报告周期可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。不需要外部器件时可直接用 USB 串口监视启动日志。

## 预期行为

启动日志应包含 `ELV1 TLV ready` 行和自检结果 `self-test PASS`。随后周期性打印 `records_seen`、`obis_seen`、`bad_type`、`truncated`、`bad_length`、`bad_obis` 与时间戳。收到合法值列表条目后，每条 OBIS 打印一行，例如 `OBIS 1-0:1.8.0*255 1234.5 Wh`；八位组串值打印为十六进制。坏类型或坏长度的记录跳过一字节继续扫描，截断的输入保留等待后续字节。

## 构建

```sh
source ~/esp/esp-idf/export.sh
idf.py build
```

在实例目录 `examples/esp32s3/elv1-tlv` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `self-test PASS` 和周期性计数报告；向 RX 发送合成值列表条目后确认 OBIS 输出与统计变化。协议核心的宿主机验证（合法条目、扩展长度八位组串、坏类型、截断、坏 OBIS、截断载荷）已在开发中用 `gcc -std=c11 -Wall -Wextra -Werror` 直接编译 `tlv.c` 运行通过。

## 状态

硬件状态：INCONCLUSIVE。未在真实 ELV1 电表上验证串行电文。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 退出码为 0，`warning:` 出现 0 次，`elv1-tlv.bin` 大小为 0x31d20 字节（204064 字节）。上游核查：`huirad/pysml`（MPL-2.0，pushed 2024-03-24）仅作帧形状参照，实现为独立重写，未复制任何上游代码。
