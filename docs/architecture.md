# 代码结构

Relay 将项目、工作区、智能体会话和一次任务分开处理。一个项目对应一个本地目录。工作区可复用项目目录，也可指向独立的 Git 工作树。每个智能体标签是一段可恢复的会话，每次发送消息启动一轮任务。切换界面只改变前台选择，正在运行的其他任务继续接收事件。

```text
src/
├── app/                   启动选项、单实例、语言和窗口布局
├── core/
│   ├── conversations.*    会话调度、任务状态和审批
│   ├── agentregistry.*    发现和创建智能体
│   ├── profiles.*         CLI 入口与参数偏好
│   ├── command.*          工作区命令
│   └── git/               仓库调度、扫描、预览和写入校验
├── agents/
│   ├── agent.h            单轮任务的公共接口
│   ├── stdioagent.*       握手、超时、审批与中断
│   ├── jsonrpcagent.*     请求关联、通知和服务端请求
│   ├── agentprogram.*     可执行文件与 Node.js 入口解析
│   ├── editpatches.*      Pi 与 ACP 工具变更的逐文件归并
│   ├── codex/             Codex App Server
│   ├── pi/                Pi RPC
│   ├── acp/               Agent Client Protocol
│   └── demo/              演示事件
├── transport/             JSONL 帧、进程组和退出清理
├── models/                消息窗口、文件树列表
├── viewmodels/            工作台选择与页面状态、会话差异
├── storage/               SQLite、迁移、示例记录和历史搜索
├── rendering/
│   ├── markdown/          Markdown 到 Qt 富文本
│   ├── highlight/         代码着色
│   └── diff/              多文件补丁索引和逐行预览
└── ui/
    ├── Main.qml           主窗口和键盘操作
    ├── components/        按钮、文本、选择菜单、分页输出
    ├── shell/             侧栏、工作区标题和标签栏
    ├── dialogs/           工作区、Git 表单、权限与退出确认
    ├── pages/             命令、历史、设置
    │   ├── chat/          对话、工具事件、审批和输入框
    │   └── review/        文件树、变更与代码预览
    └── themes/            颜色、字号、快捷键和图标映射
```

## 一次发送经过哪些模块

1. `Composer` 把提示词交给 `Workbench::send`。后者检查项目目录与授权状态，组装 `Turn`，从智能体注册表或离线演示获取适配器。
2. `Conversations` 先通过 `Store::beginTurn` 在同一事务内保存用户消息、清空草稿并更新会话。如果事务失败，不会启动 CLI。
3. `Agent` 的各个适配器向工作台发布相同的会话 ID、正文增量、工具活动、审批、差异与结束事件。Codex 和 ACP 共用 JSON-RPC 请求关联，Pi 直接处理自身的 RPC 事件。
4. `StdioTransport` 负责进程启动、分段 UTF-8、JSONL 和收尾。单条消息最多 32 MiB。`TaskProcess` 在 Unix 上创建独立进程组，在 Windows 上使用 Job Object。主动停止先由适配器发送协议中断，超时后清理仍在组内的进程。
5. `Conversations` 按持久会话 ID 路由事件。正文通常每 50 毫秒合并刷新一次，补丁每 300 毫秒合并一次。结束时立即提交剩余更新。SQLite 写入失败时，在内存中按到达顺序保留消息、会话 ID 和补丁，每 250 毫秒尝试重新提交。保存完成后才允许在该标签接着发消息。强制终止程序会丢失尚未写入的数据。任务完成后，当前目录对应的仓库会重新扫描。
6. 只为前台会话维护可见消息模型。关闭标签和归档工作区保留历史。重启后的新一轮通过已保存的 CLI 会话 ID 恢复上下文。意外退出时未完成的消息会标记为中断。

## 长会话和代码预览

`Messages` 用消息 ID 在 SQLite 中双向翻页，每页 80 条。历史搜索在只读连接上执行，过时的查询结果被丢弃。列表保留每段会话最新的一处命中，非空搜索最多返回 200 段会话。点击结果后先加载命中附近的消息，并按字符位置定位长消息的目标页。

已完成的普通回复使用 Markdown。流式正文先显示纯文本。超过 16,384 个 UTF-16 单元的单条消息使用分页原文视图，翻页避开代理对，复制使用完整的已保存内容。工具输出也使用分页视图。适配器会限制保留的工具输出，命令标签最多保留最近的 131,072 个 UTF-16 单元。复杂 Markdown 超过结构预算时显示转义原文。

`SessionDiff` 在后台对大补丁建立索引，按当前会话与请求版本丢弃过时的结果。`Review::Patch` 保存文件摘要，只为打开的文件生成逐行视图。代码预览最多取 512 KiB 或 6000 行，文件树最多展示 3 万个文件，优先保留有变更的文件。

## Git 和文件操作

`Repository` 在主线程持有当前仓库和预览状态，调度扫描、选择和写入。后台 `Git::Project` 对不可变快照执行一次操作。连续点击文件只保留最新预览请求，切换项目不会取消已发起的写操作。文件路径使用相对路径和 Git 的字面量路径匹配。暂存前检查文件是否已变为目录，提交前重新核对分支引用、完整 HEAD 对象 ID 和暂存区，并要求 OpenPGP 签名。工作树创建成功后，工作台在来源项目下注册新工作区。只有发起操作的对话框仍然打开且会话未切换时，才会自动跳转。

## 变更入口

| 需求 | 首先查看 | 验证 |
| --- | --- | --- |
| 适配新 CLI | [Agent](../src/agents/agent.h)、[注册表](../src/core/agentregistry.cpp)、[设置页](../src/ui/pages/SettingsPage.qml) | `agents`、`taskprocess`、`workbench` |
| 修改 Git 预览或写入 | [Git 模块](../src/core/git)、[审查页](../src/ui/pages/review) | `repository`、`repository_ui`、`filetree` |
| 修改状态保存和搜索 | [Store](../src/storage/store.h)、[消息模型](../src/models/messages.cpp) | `workbench`、`instance` |
| 修改样式、语言或布局 | [主题](../src/ui/themes/T.qml)、[启动与语言](../src/app)、[翻译表](../i18n/relay_en.ts) | `translations`、`scaling_*`、`snapshot_*` |
| 调整 Markdown 或高亮 | [渲染模块](../src/rendering) | 两个构建预设的 `transcript` |
