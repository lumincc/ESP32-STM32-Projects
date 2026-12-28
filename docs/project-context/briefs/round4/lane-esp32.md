# Round 4 brief — lane-esp32（第三批实例）

## 身份与路径
- Lane: lane-esp32
- Worktree: /home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-esp32
- Branch: lumin/lane-esp32
- 独占路径: examples/esp32s3/**、docs/decisions/lane-esp32.md
- 禁改路径: examples/stm32f4/**、tools/**、docs/decision-trail.md、docs/decisions.tsv、docs/project-context/**、AGENTS.md、README.md（除非 Lead 明确要求）

## 背景事实
- Round 1 与 Round 3 已合并：blink、uart-echo、gpio-interrupt、pwm、adc、i2c 构建 VERIFIED。
- ESP-IDF 在 ~/esp/esp-idf；运行 idf.py 前先 source ~/esp/esp-idf/export.sh。
- 板子只读；烧录、复位由操作者执行，lane 不烧录、不复位。
- vendor SDK、二进制、build/ 产物不进 git。
- 实例清单见 docs/project-context/instance-catalog.md。

## 开发方式
- 本 lane 的 grok terminal 平时开发使用 `/poteto-mode` 方式：新实例按 Feature playbook，修 bug 按 Bug fix playbook，提交前走 deslop。`/poteto-mode` 由你在终端手动触发；brief 与 playbook 冲突时以 brief 为准。

## 步骤
0. 先同步分支：`git reset --hard main`（main 已包含 Round 3 合并与轨迹），再读 AGENTS.md 与 docs/project-context/instructions.md。
1. 本轮做 3 个实例：
   - spi：SPI 传输自检（写读回环，无器件时用自检循环打印结果；GPIO MOSI 11、MISO 9、SCK 12、CS 10）。
   - wifi：WiFi 连接 + HTTP GET。SSID/密码用 sdkconfig.defaults 占位（`WIFI_SSID` / `WIFI_PASSWORD`），README 写明需 owner 提供真实配置；行为记 INCONCLUSIVE 直到实测。
   - ble：BLE 广播（BLE GATT 服务 + 广播）。
2. 每个实例：ESP-IDF C 项目，目标 esp32s3，含 sdkconfig.defaults、CMakeLists.txt、main.c、README.md（引脚、构建/烧录命令）。内部结构由你决定。
3. 在每个实例目录执行 `source ~/esp/esp-idf/export.sh && idf.py build` 验证构建；把命令与输出记入决策记录。不要烧录。
4. 写 docs/decisions/lane-esp32.md（追加 Round 4 段落）：每条结论带 `Evidence.` 与 `Verdict.`（VERIFIED / INCONCLUSIVE / REJECTED）。构建成功记 VERIFIED（仅构建）；硬件行为记 INCONCLUSIVE。
5. 代码改动与决策记录在同一提交里提交到 lumin/lane-esp32。

## 报告格式
报告 commit SHA、跑过的命令与输出、docs/decisions/lane-esp32.md 的 Evidence./Verdict.。未运行的验证明说未运行。跨边界需求走 Orca mail（orca orchestration send），不打字进别人的终端。
