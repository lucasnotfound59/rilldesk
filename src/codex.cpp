#include "codex.h"
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>

using Object = QJsonObject;

Codex::Codex(QString program, QObject *parent) : Agent(parent), executable(std::move(program)) {
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] {
        finish(stopping ? QString() : QStringLiteral("等待 Codex 响应超时，请检查 CLI 登录和项目配置。"));
    });
    connect(&process, &QProcess::started, this, [this] {
        request("initialize", {{"clientInfo", Object{{"name", "relay_desktop"},
                                                    {"title", "Relay"}, {"version", "0.1.0"}}}});
    });
    connect(&process, &QProcess::readyReadStandardOutput, this, &Codex::readLines);
    connect(&process, &QProcess::readyReadStandardError, this, [this] {
        diagnostics = (diagnostics + process.readAllStandardError()).right(2048);
    });
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish("无法启动 Codex。请在设置中指定 codex 可执行文件的完整路径。\n" + process.errorString());
        else if (error == QProcess::ReadError || error == QProcess::WriteError)
            finish("无法与 Codex 通信。\n" + process.errorString());
    });
    connect(&process, &QProcess::finished, this, [this](int code) {
        readLines();
        finish(QStringLiteral("Codex 已退出（%1）。\n%2").arg(code).arg(QString::fromUtf8(diagnostics).trimmed()));
    });
}

Codex::~Codex() {
    process.disconnect(this);
    if (process.state() != QProcess::NotRunning) {
        process.closeWriteChannel();
        if (!process.waitForFinished(250)) {
            process.kill();
            process.waitForFinished(1000);
        }
    }
}

void Codex::start(const Turn &input) {
    turn = input;
    if (!QDir(turn.directory).exists() || !QDir::isAbsolutePath(turn.directory)) {
        finish("找不到项目目录，请重新打开项目。");
        return;
    }
    // Resolve before changing cwd. Never interpret a project file as a CLI or invoke a shell.
    const QString program = executable.isEmpty() ? QStandardPaths::findExecutable("codex") : executable;
    if (!QDir::isAbsolutePath(program)) {
        finish("找不到 Codex。请安装并登录 Codex CLI，或在设置中指定完整路径。");
        return;
    }
    process.setWorkingDirectory(turn.directory);
    process.start(program, {"app-server", "--listen", "stdio://"});
    timeout.start(60000);
}

void Codex::send(const Object &object) {
    process.write(QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n');
}

void Codex::request(const QString &method, const Object &params) {
    pending.insert(++sequence, method);
    send({{"method", method}, {"id", sequence}, {"params", params}});
}

void Codex::readLines() {
    buffer += process.readAllStandardOutput();
    // Newline framing is byte-oriented. UTF-8 characters can span readyRead events.
    qsizetype start = 0;
    while (!ended) {
        const auto end = buffer.indexOf('\n', start);
        if (end < 0)
            break;
        const auto line = buffer.mid(start, end - start).trimmed();
        start = end + 1;
        if (line.isEmpty())
            continue;
        const auto doc = QJsonDocument::fromJson(line);
        if (!doc.isObject()) {
            finish("Codex 返回了无效的 JSONL 数据。");
            break;
        }
        dispatch(doc.object());
    }
    buffer.remove(0, start);
    if (buffer.size() > 32 * 1024 * 1024)
        finish("Codex 返回的单条消息过大。");
}

void Codex::dispatch(const Object &msg) {
    const auto id = msg.value("id");
    const auto method = msg.value("method").toString();
    const auto params = msg.value("params").toObject();
    if (!method.isEmpty()) {
        if (!id.isUndefined())
            serverRequest(method, id, params);
        else
            notification(method, params);
        return;
    }
    const QString op = pending.take(id.toInt());
    if (op.isEmpty())
        return;
    if (msg.contains("error")) {
        finish(op + " · " + msg["error"].toObject()["message"].toString("请求失败"));
        return;
    }
    result(op, msg["result"].toObject());
}

void Codex::result(const QString &method, const Object &payload) {
    if (stopping)
        return;
    if (method == "initialize") {
        send({{"method", "initialized"}, {"params", Object{}}});
        Object params{{"cwd", turn.directory}, {"approvalPolicy", "on-request"},
                      {"sandbox", turn.writable ? "workspace-write" : "read-only"}};
        if (!turn.model.isEmpty())
            params.insert("model", turn.model);
        if (!turn.thread.isEmpty()) {
            params.insert("threadId", turn.thread);
            params.insert("excludeTurns", true);
        }
        request(turn.thread.isEmpty() ? "thread/start" : "thread/resume", params);
    } else if (method == "thread/start" || method == "thread/resume") {
        turn.thread = payload["thread"].toObject()["id"].toString();
        if (turn.thread.isEmpty()) {
            finish("Codex 未返回会话 ID。");
            return;
        }
        emit threadReady(turn.thread);
        const QJsonArray input{Object{{"type", "text"}, {"text", turn.prompt}}};
        request("turn/start", {{"threadId", turn.thread}, {"input", input}});
    } else if (method == "turn/start") {
        turnId = payload["turn"].toObject()["id"].toString();
        timeout.stop();
    }
}

void Codex::notification(const QString &method, const Object &p) {
    if (p["threadId"].toString() != turn.thread || turn.thread.isEmpty())
        return;
    if (!turnId.isEmpty() && p.contains("turnId") && p["turnId"].toString() != turnId)
        return;
    if (method == "serverRequest/resolved") {
        const auto id = p["requestId"];
        for (int i = 0; i < approvals.size(); ++i) {
            if (approvals.at(i).first == id) {
                approvals.removeAt(i);
                if (i == 0)
                    nextApproval();
                break;
            }
        }
    } else if (method == "turn/started") {
        turnId = p["turn"].toObject()["id"].toString();
        if (!stopping)
            timeout.stop();
    } else if (method == "turn/completed") {
        const auto completed = p["turn"].toObject();
        if (!turnId.isEmpty() && completed["id"].toString() != turnId)
            return;
        const auto status = completed["status"].toString();
        stopping |= status == "interrupted";
        finish(status == "failed" ? completed["error"].toObject()["message"].toString("本轮请求失败") : QString());
    } else if (method == "item/agentMessage/delta") {
        emit assistant(p["itemId"].toString(), p["delta"].toString(), false);
    } else if (method == "turn/diff/updated") {
        emit diff(p["diff"].toString());
    } else if (method == "item/started" || method == "item/completed") {
        const Object item = p["item"].toObject();
        const auto type = item["type"].toString();
        const auto id = item["id"].toString();
        const bool done = method == "item/completed";
        const auto state = done ? item["status"].toString("completed") : QStringLiteral("running");
        if (type == "agentMessage" && done) {
            emit assistant(id, item["text"].toString(), true);
        } else if (type == "commandExecution") {
            emit activity(id, "terminal", item["command"].toString(),
                          item["aggregatedOutput"].toString().right(32000), state);
        } else if (type == "fileChange") {
            QStringList paths;
            for (const auto &change : item["changes"].toArray())
                paths << change.toObject()["path"].toString();
            if (done)
                changePaths.remove(id);
            else
                changePaths.insert(id, paths.join('\n'));
            emit activity(id, "edit", QStringLiteral("编辑 %1 个文件").arg(paths.size()), paths.join('\n'), state);
        } else if (type == "mcpToolCall" || type == "webSearch") {
            emit activity(id, "search", item["tool"].toString("搜索"), item["query"].toString(), state);
        }
    } else if (method == "error" && !p["willRetry"].toBool()) {
        finish(p["error"].toObject()["message"].toString("Codex 请求失败。"));
    }
}

void Codex::serverRequest(const QString &method, const QJsonValue &id, const Object &p) {
    const bool command = method == "item/commandExecution/requestApproval";
    const bool files = method == "item/fileChange/requestApproval";
    if (command || files) {
        if (stopping || turn.thread.isEmpty() || p["threadId"].toString() != turn.thread
            || (!turnId.isEmpty() && p["turnId"].toString() != turnId)) {
            send({{"id", id}, {"result", Object{{"decision", "decline"}}}});
            return;
        }
        const QString root = p["grantRoot"].toString();
        const auto network = p["networkApprovalContext"].toObject();
        QString title = command ? "请求运行命令" : "请求修改文件";
        QString detail = command ? p["command"].toString() : changePaths.value(p["itemId"].toString());
        if (!root.isEmpty()) {
            title = "请求本会话的目录写入权限";
            detail = root;
        } else if (!network.isEmpty()) {
            title = "请求网络访问";
            detail = network["protocol"].toString() + "://" + network["host"].toString() + "\n" + detail;
        } else if (p["kind"] == "writeStdin") {
            title = "请求向终端发送输入";
        }
        const bool identified = !detail.trimmed().isEmpty();
        if (!identified)
            detail = "缺少操作详情，无法批准此请求。";
        if (const QString dir = p["cwd"].toString(); !dir.isEmpty())
            detail += "\n" + dir;
        approvals.enqueue({id, {{"title", title}, {"detail", detail}, {"canAccept", identified},
                                {"scope", root.isEmpty() ? "允许一次" : "本会话允许"},
                                {"reason", p["reason"].toString()}}});
        if (approvals.size() == 1)
            nextApproval();
    } else {
        send({{"id", id}, {"error", Object{{"code", -32601}, {"message", "Unsupported request"}}}});
        emit activity(QString(), "info", "未支持的请求", method, "declined");
    }
}

void Codex::nextApproval() {
    emit approval(approvals.isEmpty() ? QVariantMap{} : approvals.head().second);
}

void Codex::decide(bool accept) {
    if (ended || approvals.isEmpty())
        return;
    if (accept && !approvals.head().second.value("canAccept").toBool())
        return;
    const auto decision = approvals.dequeue();
    send({{"id", decision.first}, {"result", Object{{"decision", accept ? "accept" : "decline"}}}});
    nextApproval();
}

void Codex::interrupt() {
    if (ended || stopping)
        return;
    stopping = true;
    if (turnId.isEmpty()) {
        finish();
        return;
    }
    request("turn/interrupt", {{"threadId", turn.thread}, {"turnId", turnId}});
    timeout.start(5000);
}

void Codex::finish(const QString &error) {
    if (ended)
        return;
    ended = true;
    timeout.stop();
    if (process.state() == QProcess::Running)
        process.closeWriteChannel();
    emit finished(stopping ? QString() : error, stopping);
}
