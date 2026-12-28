# Round 1 brief — lane-esp32

## 身份与路径
- Lane: lane-esp32
- Worktree: /home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-esp32
- Branch: lumin/lane-esp32
- 独占路径: examples/esp32s3/**、docs/decisions/lane-esp32.md
- 禁改路径: examples/stm32f4/**、tools/**、docs/decision-trail.md、docs/decisions.tsv、docs/project-context/**、AGENTS.md、README.md（除非 Lead 明确要求）

## 背景事实
- ESP32-S3 实例用 ESP-IDF（C / C++）。ESP-IDF 在 ~/esp/esp-idf；运行 idf.py 前先 source ~/esp/esp-idf/export.sh。
- ESP32-S3 与 STM32F4 是两个独立固件项目，板子之间无直接链路。
- 板子只读；烧录、复位由操作者执行，lane 不烧录、不复位。
- vendor SDK、二进制、build/ 产物不进 git。

## 开发方式
- 本 lane 的 grok terminal 平时开发使用 `/poteto-mode` 方式：新实例按 Feature playbook（先命名数据形状、写 throughput checkpoint、验证后才报告），修 bug 按 Bug fix playbook（先复现、再定位根因），提交前走 deslop。`/poteto-mode` 由你在终端手动触发；brief 与 playbook 冲突时以 brief 为准。

## 步骤
0. 本分支建于 origin/main（基线提交 8a0f4a7 之前）。先执行 `git reset --hard main` 把分支同步到基线，再读 AGENTS.md 与 docs/project-context/instructions.md。
1. 创建 examples/esp32s3/blink/：ESP-IDF C 项目，目标 esp32s3。GPIO 引脚默认 13（可配置），500ms 切换，ESP_LOGI 记录状态。写 sdkconfig.defaults、CMakeLists.txt、main.c、README.md（引脚、构建/烧录命令）。
2. 创建 examples/esp32s3/uart-echo/：ESP-IDF C 项目，目标 esp32s3。用 UART1（GPIO 17 TX / GPIO 16 RX）接收字节并回显。写 sdkconfig.defaults、CMakeLists.txt、main.c、README.md。
3. 在每个实例目录执行 `source ~/esp/esp-idf/export.sh && idf.py build` 验证构建；把命令与输出记入决策记录。不要烧录。
4. 写 docs/decisions/lane-esp32.md：每条结论带 `Evidence.` 与 `Verdict.`（VERIFIED / INCONCLUSIVE / REJECTED）。构建成功记 VERIFIED（仅构建）；硬件行为未烧录验证记 INCONCLUSIVE。
5. 代码改动与决策记录在同一提交里提交到 lumin/lane-esp32。

## 报告格式
报告 commit SHA、跑过的命令与输出、docs/decisions/lane-esp32.md 的 Evidence./Verdict.。未运行的验证明说未运行。跨边界需求走 Orca mail（orca orchestration send），不打字进别人的终端。
