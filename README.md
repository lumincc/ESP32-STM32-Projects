# ESP32-STM32-Projects

ESP32-S3 与 STM32F4 两个独立固件项目放在同一仓库，整理多个可全部跑通的实例项目。两块板没有直接链路，各自独立构建、烧录、验证。

## 形态与工具链

| 板 | 工具链 | 语言 |
| --- | --- | --- |
| ESP32-S3 | ESP-IDF | C / C++ |
| STM32F4 | STM32Cube / HAL + CMake | C |

## 实例目录约定

- `examples/esp32s3/<instance>/` — ESP32-S3 实例
- `examples/stm32f4/<instance>/` — STM32F4 实例

第一轮目标：每侧先跑通 blink + UART 串口回显（最小闭环）。统一烧录 / 串口验证脚本放在 `tools/`。

## 如何跑通一个实例

1. ESP32-S3：`source ~/esp/esp-idf/export.sh` 后，在实例目录运行 `idf.py build`；烧录与串口由操作者执行（`idf.py flash` / `idf.py monitor`）。
2. STM32F4：用 `arm-none-eabi-gcc` + CMake 构建；烧录与复位由操作者执行。
3. 用 `tools/` 的脚本做串口验证。

## 协作与边界

见 `AGENTS.md` 与 `docs/project-context/instructions.md`：lane 只改独占路径，共享轨迹由父协调者收口；板子只读，vendor SDK 与构建产物不进 git。
