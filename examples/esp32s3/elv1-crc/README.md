# ELV1 CRC 校验

## 目的

本实例在 ESP32-S3 上独立实现 SML 帧的 CRC16 校验：从 UART 读取字节，逐帧核对长度、除数、起止字节与 CRC16-CCITT，只报告校验结果，不解码帧内 TLV（见 `../elv1-sml` 与 `../elv1-tlv`）。它不依赖厂商硬件，校验核心按规范从第一性原理独立实现。

## 原理

CRC 参数：多项式 `0x1021`、初值 `0x0000`、不反射、无末尾异或（即 XMODEM 变体，常称 CRC16-CCITT）；ASCII `"123456789"` 的校验值为 `0x31C3`。帧布局：`0x1B` × 4 起始序列、4 字节小端声明长度、2 字节除数 `0x01 0x01`、起始字节 `0x76`、主体、`0x0A` 结束字节、2 字节小端 CRC、`0x1B` × 4 结束序列。CRC 覆盖第一个 `0x1B` 到 `0x0A`（含），不含 CRC 字段与结束序列。声明长度计除数（2）+ 起始字节（1）+ 主体 + 结束字节（1）+ CRC（2），最小 6，最大 `CONFIG_CRC_MAX_FRAME_LEN + 6`。

协议核心在 `main/crc_check.c` 中，与 ESP-IDF 解耦，可用宿主机 `gcc` 直接编译。`crc16_ccitt_update` / `crc16_ccitt` 是逐字节 MSB 优先的 CRC 实现。`crc_check_t` 用状态机 `CRC_WAIT_START` → `CRC_LENGTH` → `CRC_PAYLOAD` → `CRC_FIELD` → `CRC_END_SEQ` 解析字节流：`WAIT_START` 在 `0x1B` 连续运行中等待，首个非 `0x1B` 字节且运行长度 ≥ 4 时进入长度状态（CRC 以恰好 4 个 `0x1B` 播种，运行长度超过 4 也能对齐）；`PAYLOAD` 对除数、起始字节、主体与结束字节逐字节喂 CRC，并校验除数 `0x01 0x01`、起始字节 `0x76`、结束字节 `0x0A`；长度小于 6 或大于上限记 `bad_length`，除数/起始/结束字节或结束序列违规记 `bad_framing`；任意失败计数一次后回到 `WAIT_START` 重新同步。结束序列完成后经 `crc_frame_cb_t` 交付 `crc_frame_result_t`（声明长度、计算 CRC、期望 CRC、`ok`），CRC 不匹配记 `crc_fail`，匹配记 `frames_ok`，所有失败合计 `frames_bad`。`crc_check_stats` 返回累计计数。

`main/main.c` 只做 UART 与报告胶水：`uart_task` 读 UART1 并逐字节喂给校验器，帧回调打印一行 `frame len=... computed=0x... expected=0x... OK/FAIL`；`report_task` 每 `CONFIG_CRC_REPORT_INTERVAL_S` 秒打印一次 `frames_ok`、`frames_bad`、`crc_fail`、`bad_length`、`bad_framing` 与 `last_report_us`。启动时内置自检在独立的本地校验器上运行（不影响运行计数）：校验 `"123456789"` 的已知答案 `0x31C3`，喂入一条带正确 CRC 的合成帧（主体 `{0x42, 0x00, 0x2A}`）并断言 `frames_ok` 增 1 且回调 `ok`，再喂入 CRC 低字节被翻转的同一帧并断言 `crc_fail` 增 1，打印 `self-test PASS` / `FAIL`。

## 接线

| ESP32-S3 | 连接 |
| --- | --- |
| GPIO 17 | UART1 TX |
| GPIO 16 | UART1 RX |
| GND | 电表串行接口 GND |

串口参数为 8N1、无流控，默认波特率 9600。引脚、波特率、最大帧长与报告周期可在 `menuconfig` 中修改，默认值见 `sdkconfig.defaults`。不需要外部器件时可直接用 USB 串口监视启动日志。

## 预期行为

启动日志应包含 `ELV1 CRC ready` 行和自检结果 `self-test PASS`。随后周期性打印 `frames_ok`、`frames_bad`、`crc_fail`、`bad_length`、`bad_framing` 与时间戳。收到完整帧后，每帧打印一行，例如 `frame len=9 computed=0xXXXX expected=0xXXXX OK`；CRC 不匹配时状态为 `FAIL`。坏长度与坏帧结构在重同步后不打印帧行，只反映在周期性计数中。

## 构建

```sh
source ~/esp/esp-idf/export.sh
idf.py build
```

在实例目录 `examples/esp32s3/elv1-crc` 下执行。

## 烧录与验证

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口路径按实际设备调整。烧录后确认启动日志中的 `self-test PASS` 和周期性计数报告；向 RX 发送合成 SML 帧后确认帧行与统计变化。协议核心的宿主机验证（已知答案 `0x31C3`、合法帧、CRC 不匹配、声明长度 0、超限声明长度、坏除数、坏结束字节、坏结束序列、垃圾字节后重同步）已在开发中用 `gcc -std=c11 -Wall -Wextra -Werror` 直接编译 `crc_check.c` 运行通过（HOST PASS，10 个用例）。

## 状态

硬件状态：INCONCLUSIVE。未在真实 ELV1 电表上验证串行电文。构建状态：VERIFIED。`idf.py fullclean && idf.py build` 退出码为 0，`warning:` 出现 0 次，`elv1-crc.bin` 大小为 0x2e200 字节（188928 字节）。上游核查：`huirad/pysml`（MPL-2.0，pushed 2024-03-24）仅作帧形状参照，实现为独立重写，未复制任何上游代码。
