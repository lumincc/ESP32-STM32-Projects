# 开发流程 — GitHub 标准：阶段提交 + PR 审核

## 分支

- 分支命名：`lumin/lane-<name>-r<round>`（例如 `lumin/lane-esp32-r6`）。
- 每个 lane 从 `origin/main` 切新分支；不要在旧 lane 分支上继续叠加 round。
- 提交后 push 分支并开 PR 到 `main`。

## PR 审核

- PR 评审只读评审：只读核对 PR diff 与 `Evidence.` / `Verdict.`，不直接改 lane 分支。
- Lead 复验构建后用 `gh pr merge` 合并。
- 父协调者收口：只读核对 PR diff 与 Evidence/Verdict、复跑构建、批准后 `gh pr merge`；集成轨迹记录仍写入 `docs/decision-trail.md`，以 PR 号为锚点。

## 禁止事项

- 禁止直接 push `main`。
- 禁止本地 merge 集成提交（不再用 `Integrate lane-<name> round <N>` 本地合并方式）。
- Lane 只改独占路径（见 `docs/project-context/instructions.md`），不编辑共享轨迹文件。
- 板子只读；烧录、复位由操作者执行；vendor SDK、二进制、构建产物不进 git。
- 未运行的验证明说未运行；失败的命令不写成已完成。

## PR 必填项

见 `.github/PULL_REQUEST_TEMPLATE.md`：范围 / 实例、构建命令与结果、硬件验证 `Evidence.` / `Verdict.`、README 是否按文档标准、风险与未验证项。
