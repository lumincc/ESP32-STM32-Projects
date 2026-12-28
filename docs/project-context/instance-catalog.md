# 实例目录 — instance-catalog.md

本仓库是实例集合：`examples/esp32s3/<instance>/` 与 `examples/stm32f4/<instance>/` 各是一个可独立构建、烧录、验证的实例。每个实例文件夹由 lane 自行决定内部结构，至少含源码、构建配置与 README.md（引脚、构建/烧录命令）。构建产物与 SDK 不进 git。

## 已有实例

| 板 | 实例 | 状态 |
| --- | --- | --- |
| ESP32-S3 | blink | 构建 VERIFIED（Round 1 合并 `8d29c74`） |
| ESP32-S3 | uart-echo | 构建 VERIFIED（Round 1 合并 `8d29c74`） |
| STM32F4 | blink | 构建 VERIFIED（Round 2 合并 `71b8728`） |
| STM32F4 | uart-echo | 构建 VERIFIED（Round 2 合并 `71b8728`） |

## 第二批实例（Round 3 已下发）

STM32F4 的 gpio-interrupt、pwm、adc、i2c 已构建 VERIFIED（Round 3 合并 `c7965b6`）；ESP32-S3 同批实例运行中。

## 第三批实例（待 brief 下发）

ESP32-S3（按依赖与可验证性排序）：
1. gpio-interrupt — 按键 GPIO 中断，串口打印触发（最小、无外部器件）。
2. pwm — LED 呼吸灯，LEDC PWM 输出。
3. adc — ADC 读取，串口打印电压值。
4. i2c — I2C 读 EEPROM / 传感器（需要器件时先用 I2C 扫描）。
5. spi — SPI 读 SD 卡或传感器（需要器件时先用 SPI 传输自检）。
6. wifi — WiFi 连接 + HTTP GET（需要 SSID/密码时用占位配置，行为记 INCONCLUSIVE 直到实测）。
7. ble — BLE 广播。

STM32F4（按依赖与可验证性排序）：
1. gpio-interrupt — 按键 GPIO 中断，UART 打印触发。
2. pwm — PWM 输出（TIM PWM）。
3. adc — ADC 读取，UART 打印电压值。
4. i2c — I2C 读 EEPROM / 传感器（需要器件时先用 I2C 扫描）。
5. spi — SPI 读 SD 卡或传感器（需要器件时先用 SPI 传输自检）。
6. tim — 定时器计数 / 中断。

## 推进规则

- 一轮只下发一批 brief；lane 按 brief 构建并报告 `Evidence.` / `Verdict.`，Lead 合并并复验构建。
- 需要外部器件（传感器、SD 卡、按键）的实例，先做无器件的自检版本（扫描/传输自检），硬件行为记 INCONCLUSIVE 直到实测。
- WiFi/BLE 需要 SSID/密码时用占位配置并记 INCONCLUSIVE；owner 提供真实配置后由操作者烧录验证。
- 板子只读：烧录、复位由操作者执行。
