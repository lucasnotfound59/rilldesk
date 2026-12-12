# Relay

一个本地运行的多智能体桌面工作台原型。Qt 6 Quick、QML 和 C++20 实现，使用 SQLite 保存会话，不依赖 Qt WebEngine。

![Relay 的演示会话和代码审查](docs/preview.png)

## 试用

已构建的 Linux 工作区可以从项目根目录运行 `./build/relay`。Linux 解压包请运行 `./bin/relay`，Windows 解压包请运行 `relay.exe`。加上 `--demo` 会使用临时内存数据库，退出后不保留这次会话。

1. 首次打开会看到一个搜索防抖的示例任务。点击右侧的文件切换 Diff，点击展开按钮阅读完整代码行。
2. 选择「允许一次」或「拒绝」查看审批结果。演示项目只播放示例事件，不执行命令。输入「查看代码」或「运行测试」可重复体验。
3. 点击输入框下方的智能体名称，在演示项目中创建 Codex、Pi 或 ACP 会话。可以在回复过程中切换项目或会话，返回查看各自的进度。
4. 要使用真实 Codex，请先在终端完成 CLI 登录，点「打开本地项目」选择可信目录，再发送任务。可在设置里填写 CLI 的绝对路径与模型 ID。Windows 请指定原生 `codex.exe`。启动 GUI 时如果没有继承终端的 PATH，请直接设置可执行文件路径。

**模式由所选项目决定。** 即使使用 `--demo` 启动，打开真实目录后也会进入本地模式。真实任务可能把提示和项目上下文交给配置的模型服务。默认使用只读沙箱，可在会话设置选择「项目可写」。审批策略为 `on-request`，沙箱内的操作无需逐条确认。只处理当前会话收到的命令和文件审批请求，不自动同意额外权限。

## 构建和测试

需要 CMake 3.22+、C++20、Qt 6.8+ 的 Quick、Quick Controls 2、SQL、SQLite 驱动、SVG 图片插件和 Qt Test。使用相同版本的 Qt 可减少平台差异，原型开发使用 Qt 6.10.2。Qt SDK 自带的 `qt-cmake` 可以替代下面第一行的 `cmake`。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

| 平台 | 构建提示 |
| --- | --- |
| Linux | 用 GCC 或 Clang。发行版拆包时还要安装 QtQuick、Layouts、Controls、Templates、Window、Dialogs、QtQml Workerscript 和 Qt.labs.folderlistmodel 的 QML 模块。 |
| Windows | 在与 Qt SDK 匹配的 MSVC 或 MinGW 环境构建。多配置生成器输出到 `build/Release`，可使用 `windeployqt --qmldir qml` 加上 exe 路径收集依赖。 |
| macOS | 使用 Apple Clang 和 Qt macOS SDK。生成的 `relay.app` 可使用 `macdeployqt build/relay.app -qmldir=qml` 收集依赖。 |

测试使用进程模拟器，不需要真实账户。覆盖分段 JSONL、中文字符拆分、会话恢复、跨会话事件隔离、连续审批、中断、错误、历史分页、文件选择器与界面交互。CTest 同时在 `build/tests` 生成四种尺寸的 PNG。也可以单独运行 `./build/relay --snapshot preview.png --size 1400x900`，截图只取演示数据。

## 快捷键

macOS 上将 Ctrl 换成 Command。

| 按键 | 功能 |
| --- | --- |
| Ctrl + N / Ctrl + O | 新建会话 / 打开项目 |
| Ctrl + K / Ctrl + L | 搜索会话 / 聚焦消息框 |
| Ctrl + B / Ctrl + Shift + D | 显示或隐藏项目栏 / 变更面板 |
| Ctrl + , | 会话设置 |
| Enter / Shift + Enter | 发送 / 换行 |
| Esc | 优先关闭弹层、退出展开状态，或中断当前轮次 |

## 实现与范围

- 三端共用 Qt Quick Controls Basic、布局、浅色主题和内置字体。窗口小于 955 个逻辑像素时侧栏改为浮层，空间不够时收起变更面板。系统窗口边框、输入法和字形抗锯齿由平台提供。
- `Workbench` 协调每个会话的 `Agent`、审批队列和当前消息模型。Codex 适配器每轮用 QProcess 启动 [Codex App Server](https://learn.chatgpt.com/docs/app-server)，通过标准输入输出交换 JSONL。后续轮次按保存的 thread ID 恢复。
- 默认将项目路径、聊天记录、草稿、工具输出和最近一次 Diff 明文保存在 Qt 应用本地数据目录的 `workspace.sqlite` 中。可执行路径及上次选择由 QSettings 保存。历史首次加载 80 条，流式内容合并刷新。
- 目前用 Qt 的 Markdown 解析和简单的 Diff 着色，未引入 cmark-gfm 或 KSyntaxHighlighting。仅 Codex 支持真实任务。Pi、ACP 为演示，未实现 Git Worktree 隔离、内置登录、导入外部历史或重启续跑。并行会话若指向同一项目，将使用同一个工作目录。
- 内置 Inter、Noto Sans SC、JetBrains Mono 和 Lucide 字体，许可文件见 [assets/fonts](assets/fonts)。中文半粗体包含常用汉字与标点，常规体用于更广的字符覆盖。
