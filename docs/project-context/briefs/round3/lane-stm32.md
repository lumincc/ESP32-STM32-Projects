# Round 3 brief — lane-stm32（第二批实例）

## 身份与路径
- Lane: lane-stm32
- Worktree: /home/lumin/orca/workspaces/ESP32-STM32-Projects/lane-stm32
- Branch: lumin/lane-stm32
- 独占路径: examples/stm32f4/**、docs/decisions/lane-stm32.md
- 禁改路径: examples/esp32s3/**、tools/**、docs/decision-trail.md、docs/decisions.tsv、docs/project-context/**、AGENTS.md、README.md（除非 Lead 明确要求）

## 背景事实
- Round 2 已合并（`71b8728`）：blink 与 uart-echo 构建 VERIFIED。工具链已安装：`arm-none-eabi-gcc` 16.2.0、openocd；STM32CubeF4 在 `~/stm32-hal/STM32CubeF4`；CMake 构建需用绝对路径 `CMAKE_TOOLCHAIN_FILE`（`examples/stm32f4/cmake/arm-none-eabi-toolchain.cmake`）与 `-DSTM32_HAL_PATH=$HOME/stm32-hal/STM32CubeF4`。
- 板子只读；烧录、复位由操作者执行，lane 不烧录、不复位。
- vendor SDK、二进制、build/ 产物不进 git。
- 实例清单见 docs/project-context/instance-catalog.md。

## 开发方式
- 本 lane 的 grok terminal 平时开发使用 `/poteto-mode` 方式：新实例按 Feature playbook，修 bug 按 Bug fix playbook，提交前走 deslop。`/poteto-mode` 由你在终端手动触发；brief 与 playbook 冲突时以 brief 为准。

## 步骤
0. 先同步分支：`git reset --hard main`（main 已包含 Round 2 合并与实例目录），再读 AGENTS.md 与 docs/project-context/instructions.md。
1. 本轮做 4 个实例（按可验证性排序）：
   - gpio-interrupt：按键 GPIO 中断，UART 打印触发（PA0）。
   - pwm：PWM 输出，TIM PWM（PA1，TIM2 CH2）。
   - adc：ADC 读取，UART 打印电压值（PA4，ADC1 CH4）。
   - i2c：I2C 扫描（地址 0x20–0x7F），UART 打印发现的设备；若无器件，扫描结果记 INCONCLUSIVE。
2. 每个实例：HAL + CMake，复用 examples/stm32f4/cmake/ 下的 toolchain、ld、hal_conf；含 CMakeLists.txt、main.c、stm32f4xx_hal_msp.c、syscalls.c、README.md（引脚、构建/烧录命令）。内部结构由你决定。
3. 在每个实例目录执行 `cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<绝对路径>/cmake/arm-none-eabi-toolchain.cmake -DSTM32_HAL_PATH=$HOME/stm32-hal/STM32CubeF4 && cmake --build build` 验证构建；把命令与输出记入决策记录。不要烧录。
4. 写 docs/decisions/lane-stm32.md（追加 Round 3 段落）：每条结论带 `Evidence.` 与 `Verdict.`（VERIFIED / INCONCLUSIVE / REJECTED）。构建成功记 VERIFIED（仅构建）；硬件行为记 INCONCLUSIVE。
5. 代码改动与决策记录在同一提交里提交到 lumin/lane-stm32。

## 报告格式
报告 commit SHA、跑过的命令与输出、docs/decisions/lane-stm32.md 的 Evidence./Verdict.。未运行的验证明说未运行。跨边界需求走 Orca mail（orca orchestration send），不打字进别人的终端。
