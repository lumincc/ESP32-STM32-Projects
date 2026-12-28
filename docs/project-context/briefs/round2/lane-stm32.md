# Round 2 brief — lane-stm32

## 身份与路径
- Lane: lane-stm32
- Worktree: /home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-stm32
- Branch: lumin/lane-stm32
- 独占路径: examples/stm32f4/**、docs/decisions/lane-stm32.md
- 禁改路径: examples/esp32s3/**、tools/**、docs/decision-trail.md、docs/decisions.tsv、docs/project-context/**、AGENTS.md、README.md（除非 Lead 明确要求）

## 背景事实
- Round 1 骨架已合并到 main（`627fbb5`，`examples/stm32f4/blink/` 与 `examples/stm32f4/uart-echo/`）。
- Owner 已决定：由 lane-stm32 按 apt 安装 `gcc-arm-none-eabi`、`openocd`，并下载 STM32Cube HAL；`st-flash` 暂不安装（openocd 优先）。
- ESP32-S3 与 STM32F4 是两个独立固件项目，板子之间无直接链路。
- 板子只读；烧录、复位由操作者执行，lane 不烧录、不复位。
- vendor SDK、二进制、build/ 产物不进 git；HAL SDK 下载到本地目录，不提交。

## 开发方式
- 本 lane 的 grok terminal 平时开发使用 `/poteto-mode` 方式：新实例按 Feature playbook，修 bug 按 Bug fix playbook，提交前走 deslop。`/poteto-mode` 由你在终端手动触发；brief 与 playbook 冲突时以 brief 为准。

## 步骤
0. 先同步分支：`git reset --hard main`（main 已包含 Round 1 合并与轨迹），再读 AGENTS.md 与 docs/project-context/instructions.md。
1. 安装工具链：`sudo apt install -y gcc-arm-none-eabi openocd`（若 sudo 需要密码或失败，停下报告 Lead，不要绕过）。验证 `arm-none-eabi-gcc --version` 与 `openocd --version`，把命令与输出记入决策记录。
2. 下载 STM32Cube HAL：下载 STM32F4 HAL 驱动包（优先官方 STM32Cube_F4 仓库的 Drivers/STM32F4xx_HAL_Driver，或 ST 官方 tarball），放到本地 `~/stm32-hal/`（仓库外）。记录来源 URL 与版本。不要提交 SDK 文件。
3. 构建两个实例：用 CMake + arm-none-eabi-gcc 构建 `examples/stm32f4/blink/`（PA5 切换，HAL_Delay(500)）与 `examples/stm32f4/uart-echo/`（USART2 PA2 TX / PA3 RX，115200 8N1 回显）。CMake 需要 `STM32_HAL_PATH` 与 toolchain 文件；toolchain 文件放在 examples/stm32f4/cmake/ 或实例目录内。构建产物只在本地 build/，不提交。
4. 写 docs/decisions/lane-stm32.md（追加 Round 2 段落）：每条结论带 `Evidence.` 与 `Verdict.`（VERIFIED / INCONCLUSIVE / REJECTED）。安装与构建成功记 VERIFIED（仅构建）；硬件行为未烧录验证记 INCONCLUSIVE。
5. 代码改动与决策记录在同一提交里提交到 lumin/lane-stm32。

## 报告格式
报告 commit SHA、跑过的命令与输出（安装、HAL 来源、构建）、docs/decisions/lane-stm32.md 的 Evidence./Verdict.。未运行的验证明说未运行。跨边界需求走 Orca mail（orca orchestration send），不打字进别人的终端。
