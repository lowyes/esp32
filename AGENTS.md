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

## 学校网关模型（hztele）也可当子代理

接口 `https://aistore.hztele.com.cn/v1`（OpenAI 兼容），配置在
`~/.config/opencode/opencode.json`（600 权限，含 key）。

provider 字符串格式：**`opencode/hztele/<模型ID>`**，模型 ID 大小写敏感。

已验证（2026-12-11）：`GLM-5.3` 能正常读文件并调用工具。

可用模型：

```
Deepseek-v4.1-flash-1017   Deepseek-v4.1-flash
kimi-k3.1-pro   kimi-k3   kimi-k2.7-code   kimi-k2.6
qwen3.7-max     qwen3.7-plus   qwen3.6-plus   qwen3.6-flash   Qwen3.8-max
GLM-5.3         GLM-5.3-flash  GLM-5.2
Doubao-Seed-2.1-pro  Doubao-Seed-2.0-Mini  Doubao-Seed-2.0-Lite
minimax-m3      minimax-m2.5
```

选型建议（2026-12-11 实测，三个模型在"查文件"和"代码理解"两轮测试中全部答对，
差别主要在速度）：

| 用途 | 模型 | 实测耗时 |
| --- | --- | --- |
| **默认主力（实现/审查/分析）** | `GLM-5.3` | 23s，最简洁 |
| 并行只读分析 | `qwen3.7-max` | 25s |
| 代码专项 | `kimi-k2.7-code` | 31s，回答最规范 |
| 需要长思考/推理 | `Deepseek-v4.1-flash-1017` | 67s（思考占大头） |
| 不推荐日常 | `Doubao-Seed-2.1-pro`、`minimax-m3` | 慢且无优势 |

注意：小样本测试只能区分速度，不能证明代码质量上限；复杂任务优先 `GLM-5.3` 或
`kimi-k2.7-code`，失败再换 `Deepseek-v4.1-flash-1017` 重试。

注意：Paseo 的模型下拉列表有缓存，新模型要重启 Paseo 才出现在 UI 里，
但 `create_agent` 直接传 provider 字符串可以立即使用。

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
