# 文档标准 — doc-standard.md

每个实例文件夹的 README.md 必须满足以下要求，缺项视为文档不完整：

1. **目的**：这个实例演示什么行为，一句话说清。
2. **原理**：用到的外设/驱动、关键参数（频率、波特率、通道、周期），以及代码如何实现（关键函数/调用路径）。
3. **接线**：引脚表（信号、默认引脚、可配置项）。需要外部器件时写明器件型号与接线；无器件时写明“不需要外部器件”。
4. **预期行为**：烧录后应该看到什么（LED 变化、串口输出格式与示例行、周期）。
5. **构建**：完整构建命令（ESP-IDF：source export.sh + idf.py build；STM32：cmake 命令）。路径必须用相对路径或 `$PWD`，禁止写死 lane worktree 的绝对路径。
6. **烧录与验证**：烧录由操作者执行；验证方法写明（串口监视命令、预期输出、可用 `tools/serial-echo-check.py` 检查回显）。
7. **状态**：当前验证状态（构建 VERIFIED / 硬件 INCONCLUSIVE），未运行的验证明说未运行。

除 README 外，lane 维护 `docs/decisions/lane-<lane>.md`（Evidence. / Verdict.），Lead 维护 `docs/decision-trail.md` 与 `docs/decisions.tsv`。共享上下文在 `docs/project-context/`，`instance-catalog.md` 记录实例清单与状态。

brief 要求 lane 在提交前按本标准补齐 README；Lead 合并前核对 README 是否满足标准。
