# ELV1 解码

## 目的

本实例在 ESP32-S3 上实现 ELV1 智能电表串行电文的纯协议核心。固件从 UART 读取字节，解析 SML 帧，校验 CRC-16，并提取 OBIS 寄存器值后周期性打印统计。它不绑定任何射频硬件，也不包含电表厂商的专有实现。

## 原理

帧以四个 `0x1B` 开始，随后是 4 字节小端长度、2 字节传输除数 `01 01`、起始字节 `0x76`、消息体、结束字节 `0x0A`、2 字节小端 CRC 和四个 `0x1B` 结束序列。CRC-16/CCITT 使用多项式 `0x1021`、初值 `0x0000`、非反射、无最终异或，覆盖起始序列到结束字节 `0x0A`。

解析器是一个逐字节状态机，依次处理起始序列、长度、传输除数、起始字节、消息体、结束字节、CRC 和结束序列。长度错误、起始字节错误或 CRC 不匹配时记录失败类别并在下一个 `0x1B` 序列处重新同步。消息体按 SML TLV 游标解码，`get_list_response` 的值列表逐条输出 OBIS、缩放后的数值和单位名称。启动时内置自检会构造一帧合成电文并经同一解析器校验。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 电表串行接口 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚与波特率可在 `menuconfig` 中修改，默认引脚和波特率见 `sdkconfig.defaults`。

## 预期行为

启动日志应包含 `ELV1 decode ready` 行和自检结果 `self-test PASS`。随后周期性打印 `frames_ok`、`frames_bad`、`crc_fail`、`dropped` 与最后成功帧的时间戳。收到有效 `get_list_response` 后，每条 OBIS 以 `OBIS a-b:c.d.e*f` 的形式打印，例如 `OBIS 1-0:1.8.0*255 1234.5 Wh`。

## 构建

```sh
idf.py build
```

在实例目录 `examples/esp32s3/elv1-decode` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `self-test PASS` 和周期性计数报告；连接电表后再确认真实帧的 OBIS 输出与 CRC 统计。

## 状态

硬件状态：INCONCLUSIVE。未在真实 ELV1 电表上验证串行电文解码。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 退出码为 0，`warning:` 出现 0 次，`elv1-decode.bin` 大小为 0x323f0 字节（205776 字节）。ELV1 评估为 INCONCLUSIVE：未核实到 ELV1 专用的宽松许可源码，协议核心按 SML 规范与公开文档从第一性原理实现。
