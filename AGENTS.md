# 本项目的工作规则（主代理 / 子代理协作）

本文件由主代理维护，供后续会话复用。修改前先确认与本机 Paseo 配置一致。

## 角色

| 角色 | 模型 | 职责 |
| --- | --- | --- |
| 主代理 Main | DeepSeek（当前会话模型） | 理解需求、拆分任务、调度、审查结果、最终交付 |
| 子代理 Worker | MiMo-V2.6-Flash | 只读分析、代码实现、调试、跑命令、测试 |

主代理是唯一调度者。子代理**不得再创建子代理**。

## 如何启动 MiMo 子代理

使用 Paseo MCP 工具 `create_agent`，参数注意 provider 字符串是**双段**的：

```json
{
  "title": "MiMo-Worker: <任务简述>",
  "provider": "opencode/opencode/mimo-v2.6-flash-free",
  "settings": { "modeId": "plan" },
  "initialPrompt": "<任务简报>",
  "notifyOnFinish": true
}
```

- `modeId: "plan"` 只读；需要改代码时用 `"build"`。
- 省略 `workspaceId` 时子代理落在当前工作区。
- 写完 `initialPrompt` 后结束当前回合并等待完成通知，不要轮询。
  需要在本轮内拿到结果时，用 `paseo wait <agentId>` 阻塞等待，然后 `paseo logs <agentId>` 取最终回复。

## 任务简报必须包含

- `task_id`：编号，例如 T-001
- `objective`：一句话目标
- `context`：背景、相关文件
- `dependencies`：前置任务
- `allowed_files`：允许修改的范围（只读任务写"禁止修改"）
- `constraints`：技术约束、禁止事项
- `acceptance_criteria`：可验证的验收标准

## 结果回报格式

子代理结尾必须使用：

```
状态: 完成 | 失败 | 部分完成
结论: ...
风险: ...
建议: ...
读取/修改的文件: ...
执行的命令: ...
测试结果: ...
```

主代理必须抽查子代理的结论（自己读关键文件或跑命令），不得直接转述未经核实的说法。

## 调度限制

- 默认最大并发子代理：3
- 单个任务最大自动重试：2
- 有依赖的任务串行；无依赖的并行
- 需要并行改代码时使用独立 git worktree，避免同文件冲突

## 环境备注（2026-12-08 验证）

- Paseo 0.19.1，单机 daemon（`srv_DtTCcnRossNx`），Paseo 工具已在本会话可用。
- `provider: "opencode/mimo-v2.6-flash-free"` 会被拒绝（报 "OpenCode model must be provider/model"）；
  正确写法是 `opencode/opencode/mimo-v2.6-flash-free`。
- Agent Profiles 只能在 Desktop UI 创建（Settings → Host → Agent profiles），没有 CLI/MCP 写入接口。
