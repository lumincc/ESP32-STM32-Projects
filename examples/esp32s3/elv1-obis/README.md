# ELV1 OBIS 文本行解析

## 目的

本实例在 ESP32-S3 上独立实现 OBIS 文本行解析层：从 UART 读取以换行结尾的文本行，解析 OBIS 寄存器代码、数值与单位，查注册表并校验范围，打印接受结果或拒绝原因，并周期性报告统计与各寄存器的最新值。它不处理 SML 帧封装（见 `../elv1-sml`）与 TLV 二进制遍历（见 `../elv1-tlv`），也不依赖厂商硬件，解析核心按 OBIS `a-b:c.d.e*f` 文法从第一性原理独立实现。

## 原理

文本行文法为 `[OBIS ]<a>-<b>:<c>.<d>.<e>*<f> <value> <unit>`，`OBIS ` 前缀可选，数值带可选符号的十进制小数，单位区分大小写精确匹配。`obis_parse_code` 严格校验六个组均为 `0..255` 的十进制数字且分隔符与顺序固定，尾随字符拒绝；`obis_parse_line` 先解析代码与数值，再按未知寄存器、坏单位、超范围的顺序校验。注册表为静态表，含 12 条目：电量 `1-0:1.8.0*255`（`energy_import`，Wh，0..10000000）、`1-0:2.8.0*255`（`energy_export`，Wh，0..10000000）；功率 `1-0:1.7.0*255`、`1-0:2.7.0*255`（W，-100000..100000）、`1-0:3.7.0*255`、`1-0:4.7.0*255`（var，-100000..100000）；电压 `1-0:21.7.0*255`、`1-0:51.7.0*255`、`1-0:71.7.0*255`（V，0..500）；电流 `1-0:31.7.0*255`、`1-0:61.7.0*255`、`1-0:81.7.0*255`（A，0..200）。状态枚举 `OBIS_OK`、`OBIS_BAD_CODE`、`OBIS_UNKNOWN_REGISTER`、`OBIS_BAD_VALUE`、`OBIS_BAD_UNIT`、`OBIS_OUT_OF_RANGE`。

协议核心在 `main/obis.c` 中，与 ESP-IDF 解耦，可用宿主机 `gcc` 直接编译。`obis_lookup` 线性查表，`obis_register_count` / `obis_register_at` 枚举注册表，`obis_format_code` 输出规范代码形式。

`main/main.c` 只做 UART 与报告胶水：`uart_task` 用静态行缓冲区按 `\n` 组装行，忽略 `\r` 与空行，超长行整行丢弃；每条完整行调用 `obis_parse_line` 并更新 `obis_stats_t`（`lines_seen`、`accepted`、`unknown`、`bad_code`、`bad_value`、`bad_unit`、`out_of_range`），接受时更新仅存于 `main.c` 的最新值缓存（按代码查表），打印 `OBIS <code> name=<name> value=<%.3f> unit=<unit>`，拒绝时打印 `OBIS reject reason=<status-name> line=<line>`。`report_task` 每 `CONFIG_OBIS_REPORT_INTERVAL_S` 秒打印一次统计计数，并对每个已知寄存器打印一行最新值或 `no-data`。启动时内置自检用纯核心验证有效电量、功率、电压、电流行（其中一条带 `OBIS ` 前缀），以及未知寄存器、坏单位、超范围、坏代码，打印 `self-test PASS` / `FAIL`。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 电表串行接口 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、行缓冲长度与报告周期可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。不需要外部器件时可直接用 USB 串口监视启动日志。

## 预期行为

启动日志应包含 `ELV1 OBIS ready` 行和自检结果 `self-test PASS`。随后周期性打印 `stats lines_seen=...` 计数行，并对 12 个寄存器各打印一行 `OBIS <code> name=<name> value=<%.3f> unit=<unit>` 或 `no-data`。收到合法行后打印接受行，例如 `OBIS 1-0:1.8.0*255 name=energy_import value=1234.500 unit=Wh`；收到未知寄存器、坏单位或超范围行后打印 `OBIS reject reason=... line=...`。空行被忽略，超长行整行丢弃。

## 构建

```sh
source ~/esp/esp-idf/export.sh
idf.py build
```

在实例目录 `examples/esp32s3/elv1-obis` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `self-test PASS` 和周期性统计报告；向 RX 发送合成行（如 `1-0:1.8.0*255 1234.5 Wh`）后确认接受输出与统计变化，发送未知寄存器或坏单位行后确认拒绝输出。协议核心的宿主机验证（全部 12 个寄存器、未知寄存器、坏单位、超范围、坏代码、`OBIS ` 前缀）已用 `gcc -std=c11 -Wall -Wextra -Werror` 直接编译 `obis.c` 运行通过。

## 状态

硬件状态：INCONCLUSIVE。未在真实 ELV1 电表上验证串行电文。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 退出码为 0，`warning:` 出现 0 次，`elv1-obis.bin` 大小为 0x33760 字节（210784 字节）。上游核查：`huirad/pysml`（MPL-2.0，pushed 2024-03-24）仅作形状参照，实现为独立重写，未复制任何上游代码。
