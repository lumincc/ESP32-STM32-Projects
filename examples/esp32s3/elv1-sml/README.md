# ELV1 SML 解码

## 目的

本实例在 ESP32-S3 上实现 SML（Smart Message Language）电文的纯协议核心：从 UART 读取字节，解析 SML 帧，校验 CRC-16，提取 `get_list_response` 中的 OBIS 寄存器值，并周期性打印帧统计。它不绑定任何射频或电表厂商硬件，协议核心按 SML 规范从第一性原理独立实现。

## 原理

帧以四个 `0x1B` 开始，随后是 4 字节小端长度、2 字节传输除数 `01 01`、起始字节 `0x76`、消息体、结束字节 `0x0A`、2 字节小端 CRC 和四个 `0x1B` 结束序列。长度字段计入除数、起始字节、消息体、结束字节和 CRC 的字节数。CRC-16/CCITT 使用多项式 `0x1021`、初值 `0x0000`、非反射、无最终异或，覆盖起始序列到结束字节 `0x0A`。

协议核心在 `sml.c` 中，与 ESP-IDF 解耦。`sml_decoder_t` 持有逐字节状态机（`SML_WAIT_START`、`SML_LENGTH`、`SML_DIVISOR`、`SML_START_BYTE`、`SML_BODY`、`SML_END_BYTE`、`SML_CRC`、`SML_END_SEQ`）和帧计数。`sml_decoder_feed` 逐字节推进状态机，长度越界、除数错误、起始/结束字节错误或 CRC 不匹配时计入失败并在下一个 `0x1B` 序列处重新同步。消息体按 SML TLV 游标解码：消息头（传输标识、组号、中止标志、消息体列表），消息体类型为 4（`get_list_response`）时解码值列表，其余类型按列表元素数跳过。每个 OBIS 条目经 `sml_obis_cb_t` 回调交付，回调收到 OBIS 六字节、缩放后的整数值、缩放指数和单位（或原始字节值）。

`main.c` 只做 UART 与报告胶水：`uart_task` 把 UART1 字节喂给解码器，`print_obis` 把回调值格式化为 `OBIS a-b:c.d.e*f` 行（正缩放放大、负缩放输出小数、单位查表 27..37），`report_task` 周期打印计数。启动时内置自检构造一帧合成电文（OBIS `1-0:1.8.0*255`，值 12345，缩放 -1，单位 30 Wh），经同一解析器校验并打印 `self-test PASS`/`FAIL`。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 电表串行接口 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、最大帧长与报告周期可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。

## 预期行为

启动日志应包含 `ELV1 SML ready` 行和自检结果 `self-test PASS`。随后周期性打印 `frames_ok`、`frames_bad`、`crc_fail`、`decode_fail`、`obis_seen` 与时间戳。收到有效 `get_list_response` 后，每条 OBIS 打印一行，例如 `OBIS 1-0:1.8.0*255 1234.5 Wh`。坏 CRC 的帧计入 `crc_fail` 并丢弃，解码失败的帧计入 `decode_fail`。

## 构建

```sh
source ~/esp/esp-idf/export.sh
idf.py build
```

在实例目录 `examples/esp32s3/elv1-sml` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `self-test PASS` 和周期性计数报告；连接电表后再确认真实帧的 OBIS 输出与 CRC 统计。协议核心的宿主机验证（合法帧、坏 CRC、截断重同步）已在开发中用 `gcc` 直接编译 `sml.c` 运行通过。

## 状态

硬件状态：INCONCLUSIVE。未在真实 ELV1 电表上验证串行电文解码。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 退出码为 0，`warning:` 出现 0 次，`elv1-sml.bin` 大小为 0x321d0 字节（205264 字节）。上游核查：`huirad/pysml`（MPL-2.0，pushed 2024-03-24）与 `lrswss/esp32-sml-multi-reader`（Apache-2.0，pushed 2023-04-08）仅作帧形状参照，GPL-3.0 与无许可证候选排除；实现为独立重写，未复制任何上游代码。
