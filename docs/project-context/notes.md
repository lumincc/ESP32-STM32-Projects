# 任务板 — notes.md

## Round 1

| Lane | 任务 | 状态 |
| --- | --- | --- |
| lane-esp32 | ESP32-S3 blink + UART 串口回显（`examples/esp32s3/`） | 已合并（构建 VERIFIED，硬件 INCONCLUSIVE） |
| lane-stm32 | STM32F4 blink + UART 串口回显（`examples/stm32f4/`） | 已合并（骨架，工具链缺失，INCONCLUSIVE） |
| lane-tools | 统一烧录 / 串口验证脚本（`tools/`） | 已合并（dry-run VERIFIED） |

## Done

- Round 1 lane-tools：`f0c832f`，合并 `c9bb0b3`。
- Round 1 lane-stm32：`7ab39d27`，合并 `627fbb5`（骨架 only）。
- Round 1 lane-esp32：`ae6564f`，合并 `8d29c74`（构建 VERIFIED）。

## 待 Lead 确认的工具链缺口

- STM32F4：本地未探查到 `arm-none-eabi-gcc`、`openocd`、`st-flash` 的安装路径；STM32Cube / HAL SDK 的本地位置未确认。
- ESP32-S3：`~/esp/esp-idf` 已探查且 `~/.espressif/tools` 已安装工具；`idf.py` 尚未在当前 shell PATH 中（需 `source ~/esp/esp-idf/export.sh` 后可用）——未实际运行 `idf.py build`，验证未运行。
- 串口工具：`python3` + pyserial 3.5、`esptool.py`、`cmake` 已探查可用。
