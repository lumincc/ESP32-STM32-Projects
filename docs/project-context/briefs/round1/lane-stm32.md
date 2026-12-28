# Round 1 brief — lane-stm32

## 身份与路径
- Lane: lane-stm32
- Worktree: /home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-stm32
- Branch: lumin/lane-stm32
- 独占路径: examples/stm32f4/**、docs/decisions/lane-stm32.md
- 禁改路径: examples/esp32s3/**、tools/**、docs/decision-trail.md、docs/decisions.tsv、docs/project-context/**、AGENTS.md、README.md（除非 Lead 明确要求）

## 背景事实
- STM32F4 实例用 STM32Cube / HAL（C），目标 STM32F407。
- ESP32-S3 与 STM32F4 是两个独立固件项目，板子之间无直接链路。
- 板子只读；烧录、复位由操作者执行，lane 不烧录、不复位。
- vendor SDK、二进制、build/ 产物不进 git。
- 父协调者已探查：本地未确认 arm-none-eabi-gcc、openocd、st-flash 的安装路径，STM32Cube / HAL SDK 的本地位置未确认。

## 开发方式
- 本 lane 的 grok terminal 平时开发使用 `/poteto-mode` 方式：新实例按 Feature playbook（先命名数据形状、写 throughput checkpoint、验证后才报告），修 bug 按 Bug fix playbook（先复现、再定位根因），提交前走 deslop。`/poteto-mode` 由你在终端手动触发；brief 与 playbook 冲突时以 brief 为准。

## 步骤
0. 本分支建于 origin/main（基线提交 8a0f4a7 之前）。先执行 `git reset --hard main` 把分支同步到基线，再读 AGENTS.md 与 docs/project-context/instructions.md。
1. 先探查工具链：查找 arm-none-eabi-gcc、openocd、st-flash 的路径，以及 STM32Cube / HAL SDK 的本地位置；把探查结果（命令与输出）记入决策记录。
2. 若工具链齐备：创建 examples/stm32f4/blink/（HAL，GPIO PA5 切换，500ms）和 examples/stm32f4/uart-echo/（USART2，PA3 RX / PA2 TX 回显），各写 CMakeLists.txt、main.c、README.md（引脚、构建/烧录命令），并构建验证。
   若工具链缺失：只写项目结构与 main.c 骨架并在决策记录中记 INCONCLUSIVE（工具链缺失），不假装构建成功；不要擅自安装工具链，先报告 Lead。
3. 写 docs/decisions/lane-stm32.md：每条结论带 `Evidence.` 与 `Verdict.`（VERIFIED / INCONCLUSIVE / REJECTED）。构建成功记 VERIFIED（仅构建）；硬件行为未烧录验证记 INCONCLUSIVE。
4. 代码改动与决策记录在同一提交里提交到 lumin/lane-stm32。

## 报告格式
报告 commit SHA、跑过的命令与输出（包括工具链探查）、docs/decisions/lane-stm32.md 的 Evidence./Verdict.。未运行的验证明说未运行。跨边界需求走 Orca mail（orca orchestration send），不打字进别人的终端。
