# Round 1 brief — lane-tools

## 身份与路径
- Lane: lane-tools
- Worktree: /home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-tools
- Branch: lumin/lane-tools
- 独占路径: tools/**、docs/decisions/lane-tools.md
- 禁改路径: examples/**、docs/decision-trail.md、docs/decisions.tsv、docs/project-context/**、AGENTS.md、README.md（除非 Lead 明确要求）

## 背景事实
- 已探查可用：cmake、python3（pyserial 3.5）、esptool.py；ESP-IDF 在 ~/esp/esp-idf（idf.py 需先 source ~/esp/esp-idf/export.sh）。
- STM32 工具链（arm-none-eabi-gcc / openocd / st-flash）本地位置未确认，脚本对缺失工具要给出明确错误。
- 板子只读；烧录、复位由操作者执行。脚本只供操作者使用：默认 dry-run，只有显式 --flash 才执行烧录动作；自动化会话不执行烧录。
- vendor SDK、二进制、build/ 产物不进 git。

## 开发方式
- 本 lane 的 grok terminal 平时开发使用 `/poteto-mode` 方式：新实例按 Feature playbook（先命名数据形状、写 throughput checkpoint、验证后才报告），修 bug 按 Bug fix playbook（先复现、再定位根因），提交前走 deslop。`/poteto-mode` 由你在终端手动触发；brief 与 playbook 冲突时以 brief 为准。

## 步骤
0. 本分支建于 origin/main（基线提交 8a0f4a7 之前）。先执行 `git reset --hard main` 把分支同步到基线，再读 AGENTS.md 与 docs/project-context/instructions.md。
1. tools/esp32-flash.sh：esptool.py 烧录封装（参数：串口、构建目录）；默认 dry-run 打印命令，--flash 才执行；先 source ~/esp/esp-idf/export.sh。
2. tools/esp32-monitor.sh：串口监视封装（idf.py monitor 或 python 串口读取）。
3. tools/stm32-flash.sh：openocd / st-flash 烧录封装；工具缺失时明确报错并退出；默认 dry-run。
4. tools/serial-echo-check.py：用 pyserial 向串口发送测试字节，等待回显并报告 pass/fail。
5. tools/README.md：说明每个脚本的用法、dry-run 与 --flash 语义、所需工具。
6. 用 --dry-run 和无设备时的 serial-echo-check.py 实际运行验证脚本行为，把命令与输出记入决策记录；不要烧录任何板子。
7. 写 docs/decisions/lane-tools.md：每条结论带 `Evidence.` 与 `Verdict.`（VERIFIED / INCONCLUSIVE / REJECTED）。dry-run 行为验证记 VERIFIED；真实烧录/回显未实测记 INCONCLUSIVE。
8. 代码改动与决策记录在同一提交里提交到 lumin/lane-tools。

## 报告格式
报告 commit SHA、跑过的命令与输出、docs/decisions/lane-tools.md 的 Evidence./Verdict.。未运行的验证明说未运行。跨边界需求走 Orca mail（orca orchestration send），不打字进别人的终端。
