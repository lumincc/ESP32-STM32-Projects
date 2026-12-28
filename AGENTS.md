# AGENTS.md — ESP32-STM32-Projects

## 项目是什么

ESP32-S3 与 STM32F4 两个独立固件项目放在同一仓库，整理多个可全部跑通的实例项目。两块板没有直接链路，各自独立构建、烧录、验证。

- ESP32-S3：ESP-IDF（C / C++）。
- STM32F4：STM32Cube / HAL（C）。
- 第一轮目标：每侧先跑通 blink + UART 串口回显（最小闭环）。

## 工具链与构建

- ESP32-S3：本地 ESP-IDF 位于 `~/esp/esp-idf`（已探查，工具已安装于 `~/.espressif/tools`，含 xtensa-esp-elf）。构建前先 `source ~/esp/esp-idf/export.sh`，再在实例目录运行 `idf.py build`。烧录 / 串口由 `idf.py flash` / `idf.py monitor` 完成，实际烧录与复位由操作者执行。
- STM32F4：STM32Cube / HAL + CMake，工具链为 `arm-none-eabi-gcc`。本地尚未探查到 `arm-none-eabi-gcc`、`openocd`、`st-flash` 的安装路径，需 Lead 确认（见 `docs/project-context/notes.md` 缺口）。
- 统一烧录 / 串口验证脚本放在 `tools/`（lane-tools 独占）。
- 本地已探查：`cmake`、`python3`（pyserial 3.5）、`esptool.py` 可用。

## 证据规则

- 每个决策记录写 `Evidence.`（可复查的事实：命令、输出、commit SHA、文件路径）与 `Verdict.`（`VERIFIED` / `INCONCLUSIVE` / `REJECTED`）。
- `INCONCLUSIVE` 保持不变，不凭猜测升级为 `VERIFIED`。
- 未运行的验证明说未运行；失败的命令不写成已完成。
- Lane 在 `docs/decisions/lane-<lane>.md` 写决策记录；父协调者在合并时把 Evidence/Verdict 并入 `docs/decision-trail.md` 并在 `docs/decisions.tsv` 追加一行。

## 边界

- 板子只读：自动化会话不写、复位、烧录；烧录与复位由操作者执行。
- Vendor 固件、SDK 二进制、`target/`、`build/`、构建产物不进 git（见 `.gitignore`）。
- Lane 只改独占路径（见 `docs/project-context/instructions.md` 所有权表），不编辑共享轨迹文件（`docs/decision-trail.md`、`docs/decisions.tsv`、`docs/project-context/**`）。
- 跨边界沟通走 Orca mail（`orca orchestration send / check / reply`），不打字进别人的终端，不轮询。

## 开发方式（硬性要求）

- 每个 lane 的 grok terminal 平时开发必须使用 `/poteto-mode`：新实例按 Feature playbook（先命名数据形状、写 throughput checkpoint、验证后才报告），修 bug 按 Bug fix playbook（先复现、再定位根因），提交前走 deslop。`/poteto-mode` 由终端手动触发；brief 与 playbook 冲突时以 brief 为准。
- 标准工程技能（`.agents/skills/`）已同步到每个 lane worktree，lane 应按相关 skill 执行（例如 `test-driven-development`、`debugging-and-error-recovery`、`documentation-and-adrs`）。
- 流程：每轮从 `origin/main` 切新分支 `lumin/lane-<name>-r<round>`，提交后 push 并开 PR 到 `main`；禁止直接 push `main`，禁止本地 merge 集成。Lead 复验构建后用 `gh pr merge` 合并，见 `docs/dev-process.md`。

## 共享上下文指针

- 共享事实源：`docs/project-context/instructions.md`
- 任务板：`docs/project-context/notes.md`
- 共享轨迹：`docs/decision-trail.md`、`docs/decisions.tsv`
- Brief 放在 `docs/project-context/briefs/`，父先提交，再交给对应 lane 的终端。
