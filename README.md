# AIM 2627 C++ OOP Coursework 02

仓库拣货机器人任务分配系统。全部任务规格见 [Problem.pdf](Problem.pdf)。
运行与排查见 [docs/README.md](docs/README.md)，设计与调试记录见
[docs/DESIGN.md](docs/DESIGN.md)。

```bash
cmake -S . -B build
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/debug_task
```

## 修改范围

- 可以修改：`include/`、`src/`、`README.md`、`docs/`。
- 不要修改：`tests/`、`tools/`、`.github/`、`CMakeLists.txt`、`Problem.pdf`。
- `src/debug/main.cpp` 是 Q4 的独立调试任务；不要通过绕开缺陷的输出方式得分。

## ROS 2 演示

ROS 2 部分在 `ros2_ws/` 中独立构建，复用 `include/` 和 `src/` 的核心实现。课程使用 ROS 2 Jazzy，演示不依赖硬件。命令见题面 Q2。

## 文档交付

在 `docs/README.md` 和 `docs/DESIGN.md` 中完成 Q5。初始文件只是提示骨架，正式要求以题面为准。

## Agent 会话归档

允许并鼓励合理使用 AI 辅助开发，但必须保留可核对的过程记录。参照 Python CW 与 C++ Assessment 01，本作业使用 Agent Session Commit（AgentLedger）v0.1.5。

在个人学生仓库根目录配置，不要在教师完整目录或其他项目中安装：

```bash
python -m venv .venv-agent-session-commit
source .venv-agent-session-commit/bin/activate
python -m pip install --index-url https://pypi.org/simple 'agent-session-commit[pre-commit]==0.1.5'
agent-session-commit install --pre-commit
agent-session-commit status
```

每次正常 `git commit` 后，post-commit hook 会把新增 AI 会话打包到 `.agent-sessions/bundles/` 并 amend 到同一提交。`.agent-sessions/bundles/` 必须提交；`.agent-sessions/source/` 与 `.venv-agent-session-commit/` 已忽略。没有使用 AI 时，在 README 末尾明确声明并提供开发记录。

提交前检查：

```bash
git rev-parse HEAD
git show --stat HEAD -- .agent-sessions/
```

## AI 使用与开发过程

本次开发使用了 ChatGPT Work Mode（Codex）。AI 协助阅读题面与公开测试，
实现 Inventory、两种 DispatchPolicy、Scheduler、Trace 和 app 输入工具，
修复 Q4，编写本地演示、补充验证程序及技术文档。
这些是 AI 辅助生成的实现，学生仍须实际复测、理解并能独立解释全部代码。

没有采用修改测试或构建配置、绕过修改白名单、硬编码验收输出、
在 ROS 节点复制调度算法、把未执行的测试记为通过等做法。
Q4 特别保留“第一个空闲站库存不足即拒绝”的原控制流。
验证证据与环境限制见 docs/DESIGN.md 和 docs/README.md。

当前会话只能写入 D:/cpp，因此在其中保留了一份带原 Git 信息的工作副本；
用户 Documents/GitHub 中的原仓库未被修改，也未提交或推送任何内容。
2026-11-27 的人工过程摘要位于
`.agent-sessions/bundles/2026-11-27-workmode-manual-record.md`。
这份摘要不是 Agent Session Commit v0.1.5 自动生成的原始会话归档。
尝试安装指定归档工具时，网络连接被当前环境拒绝，未能完成工具安装、hook 配置和正式归档。
不能把本次归档状态描述为已满足提交要求；提交前须在可联网的环境中按上文安装并核对，
同时保留本次会话的真实导出记录。若仍无法完整导出，应向教师如实说明缺失范围。
