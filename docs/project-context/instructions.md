# 共享事实源 — instructions.md

## 项目形态

ESP32-S3 与 STM32F4 两个独立固件项目，放在同一个仓库，整理多个可全部跑通的实例项目。两块板没有直接链路。

- ESP32-S3：ESP-IDF（C / C++）。
- STM32F4：STM32Cube / HAL（C）。
- 实例目录约定：`examples/esp32s3/<instance>/` 与 `examples/stm32f4/<instance>/`。

## 工具链

- ESP32-S3：本地 ESP-IDF 位于 `~/esp/esp-idf`；构建前 `source ~/esp/esp-idf/export.sh`，然后 `idf.py build` / `idf.py flash` / `idf.py monitor`。
- STM32F4：STM32Cube / HAL + CMake，`arm-none-eabi-gcc` 工具链；本地安装状态待 Lead 确认。
- 统一烧录 / 串口验证脚本：`tools/`。

## Lane 拓扑与所有权

| 所有者 | 独占路径 |
| --- | --- |
| Lead / 父协调者 | `AGENTS.md`、`docs/project-context/**`、`docs/decision-trail.md`、`docs/decisions.tsv` |
| lane-esp32 | `examples/esp32s3/**`、`docs/decisions/lane-esp32.md` |
| lane-stm32 | `examples/stm32f4/**`、`docs/decisions/lane-stm32.md` |
| lane-tools | `tools/**`、`docs/decisions/lane-tools.md` |

Lane 不编辑共享轨迹文件；父在合并时把 lane 决策记录并入共享轨迹。Brief 放在 `docs/project-context/briefs/`，父先提交，再交给对应 lane 的终端。跨边界沟通走 Orca mail，不打字进别人的终端，不轮询。

## 第一轮目标

每侧先跑通 blink + UART 串口回显（最小闭环）：

- lane-esp32：`examples/esp32s3/` 下 blink + UART 回显实例。
- lane-stm32：`examples/stm32f4/` 下 blink + UART 回显实例。
- lane-tools：`tools/` 下统一烧录 / 串口验证脚本。

## 开发方式

- 每个 lane 的 grok terminal 平时开发必须使用 `/poteto-mode`（Feature / Bug fix playbook、提交前 deslop）；标准工程技能（`.agents/skills/`）已同步到每个 lane worktree，lane 按相关 skill 执行。
- 流程：每轮从 `origin/main` 切新分支 `lumin/lane-<name>-r<round>`，push 并开 PR 到 `main`；禁止直接 push `main`、禁止本地 merge。Lead 复验构建后用 `gh pr merge` 合并，见 `docs/dev-process.md`。

## 边界

- 板子只读：自动化会话不写、复位、烧录；烧录与复位由操作者执行。
- Vendor 固件、SDK 二进制、`target/`、`build/`、构建产物不进 git。
- 证据规则：`Evidence.` / `Verdict.`（`VERIFIED` / `INCONCLUSIVE` / `REJECTED`）；`INCONCLUSIVE` 不凭猜测升级；未运行的验证明说未运行。
