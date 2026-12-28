# 任务板 — notes.md

## Round 1（待下发）

| Lane | 任务 | 状态 |
| --- | --- | --- |
| lane-esp32 | ESP32-S3 blink + UART 串口回显（`examples/esp32s3/`） | 待下发 |
| lane-stm32 | STM32F4 blink + UART 串口回显（`examples/stm32f4/`） | 待下发 |
| lane-tools | 统一烧录 / 串口验证脚本（`tools/`） | 待下发 |

## Done

（暂无）

## 待 Lead 确认的工具链缺口

- STM32F4：本地未探查到 `arm-none-eabi-gcc`、`openocd`、`st-flash` 的安装路径；STM32Cube / HAL SDK 的本地位置未确认。
- ESP32-S3：`~/esp/esp-idf` 已探查且 `~/.espressif/tools` 已安装工具；`idf.py` 尚未在当前 shell PATH 中（需 `source ~/esp/esp-idf/export.sh` 后可用）——未实际运行 `idf.py build`，验证未运行。
- 串口工具：`python3` + pyserial 3.5、`esptool.py`、`cmake` 已探查可用。
