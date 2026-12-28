# Round 5 brief — lane-esp32（文档补齐）

## 身份与路径
- Lane: lane-esp32
- Worktree: /home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-esp32
- Branch: lumin/lane-esp32
- 独占路径: examples/esp32s3/**、docs/decisions/lane-esp32.md
- 禁改路径: examples/stm32f4/**、tools/**、docs/decision-trail.md、docs/decisions.tsv、docs/project-context/**、AGENTS.md、README.md（除非 Lead 明确要求）

## 背景事实
- Round 1 与 Round 3 已合并：blink、uart-echo、gpio-interrupt、pwm、adc、i2c 构建 VERIFIED。Round 4（spi、wifi、ble）仍在运行——本轮只补文档，不改代码。
- 文档标准见 docs/project-context/doc-standard.md：每个 README 必须有目的、原理、接线、预期行为、构建、烧录与验证、状态；构建命令用相对路径或 $PWD，禁止写死 lane worktree 绝对路径。
- ESP-IDF 在 ~/esp/esp-idf；运行 idf.py 前先 source ~/esp/esp-idf/export.sh。
- 板子只读；烧录、复位由操作者执行，lane 不烧录、不复位。

## 开发方式
- 本 lane 的 grok terminal 平时开发使用 `/poteto-mode` 方式：修文档按 Refactoring playbook 的最小改动原则，提交前走 deslop。`/poteto-mode` 由你在终端手动触发；brief 与 playbook 冲突时以 brief 为准。

## 步骤
0. 先同步分支：`git reset --hard main`，再读 docs/project-context/doc-standard.md 与 AGENTS.md。
1. 按文档标准补齐 examples/esp32s3/ 下 6 个已有实例的 README.md（blink、uart-echo、gpio-interrupt、pwm、adc、i2c）。只改 README，不改代码。检查并删除 build/ 与 sdkconfig 生成物（应被 .gitignore 忽略）。
2. 在 docs/decisions/lane-esp32.md 追加 Round 5 段落：每个 README 的补齐情况带 `Evidence.` 与 `Verdict.`（文档补齐 VERIFIED；硬件行为仍 INCONCLUSIVE）。
3. 代码改动与决策记录在同一提交里提交到 lumin/lane-esp32。

## 报告格式
报告 commit SHA、补齐的 README 清单、docs/decisions/lane-esp32.md 的 Evidence./Verdict.。未运行的验证明说未运行。跨边界需求走 Orca mail（orca orchestration send），不打字进别人的终端。
