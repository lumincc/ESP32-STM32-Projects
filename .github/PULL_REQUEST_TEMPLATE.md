## 范围 / 实例

- Lane / round:
- 实例（`examples/esp32s3/<instance>/` 或 `examples/stm32f4/<instance>/` 或 `tools/`）:
- 改动文件（只限本 lane 独占路径）:

## 构建命令与结果

- 构建命令:
- 结果（成功 / 失败，附关键输出；未运行明说未运行）:

## 硬件验证

Evidence.
- 串口 / 烧录 / 探查命令与输出:

Verdict.
- `VERIFIED` / `INCONCLUSIVE` / `REJECTED`（`INCONCLUSIVE` 不凭猜测升级）:

## README 是否按文档标准

- [ ] 实例 README 按文档标准补齐（用途、硬件、构建、烧录、串口验证、已知限制）
- [ ] 不涉及 README（说明原因）

## 风险与未验证项

- 风险:
- 未验证项（未运行的验证、只读探查未做硬件烧录等）:

## 决策记录

- `docs/decisions/lane-<lane>.md` 已写 `Evidence.` / `Verdict.`，供父协调者合并时并入共享轨迹。
