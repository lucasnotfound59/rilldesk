#include "stdioagent.h"

#include "agentregistry.h"
#include <QDir>
#include <QJsonDocument>

StdioAgent::StdioAgent(QString name, QString executable, QObject *parent)
    : Agent(parent), name(std::move(name)), executable(std::move(executable)) {
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] {
        if (state == Closing)
            process.kill();
        else if (state == Stopping)
            finish();
        else if (state == Starting)
            finish(tr("等待 %1 响应超时，请检查 CLI 登录和项目配置。").arg(this->name));
    });
    // A CLI's stderr can include credentials and raw prompts. Never persist it in the chat.
    process.setStandardErrorFile(QProcess::nullDevice());
    connect(&process, &QProcess::started, this, [this] {
        if (state == Starting)
            connected();
    });
    connect(&process, &QProcess::readyReadStandardOutput, this, [this] { readLines(); });
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            if (state == Closing)
                exited(-1);
            else
                finish(tr("无法启动 %1。\n%2").arg(this->name, process.errorString()));
        } else if (error == QProcess::ReadError || error == QProcess::WriteError) {
            finish(tr("无法与 %1 通信。\n%2").arg(this->name, process.errorString()));
        }
    });
    connect(&process, &QProcess::finished, this, &StdioAgent::exited);
}

StdioAgent::~StdioAgent() {
    // Normally shutdown has finished asynchronously before the adapter is released.
    // The owner can also be destroyed while a turn is in progress (application exit).
    process.disconnect(this);
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(1000);
    }
}

void StdioAgent::launch(const Turn &input, const QStringList &arguments) {
    if (state != Idle)
        return;
    turn = input;
    if (!QDir::isAbsolutePath(turn.directory) || !QDir(turn.directory).exists()) {
        finish(tr("找不到项目目录，请重新打开项目。"));
        return;
    }
    const auto description = AgentRegistry::describe(name, executable);
    if (!description["available"].toBool()) {
        finish(description["error"].toString());
        return;
    }
    state = Starting;
    timeout.start(60000);
    process.setWorkingDirectory(turn.directory);
    const auto program = description["executable"].toString();
    const auto interpreter = description["interpreter"].toString();
    if (interpreter.isEmpty())
        process.start(program, arguments);
    else
        process.start(interpreter, QStringList{program} + arguments);
}

void StdioAgent::ready() {
    if (state == Starting) {
        state = Running;
        timeout.stop();
    }
}

void StdioAgent::send(const Object &message) {
    if (state == Closing || state == Ended)
        return;
    const auto bytes = QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n';
    if (process.write(bytes) != bytes.size())
        finish(tr("无法向 %1 发送请求。").arg(name));
}

void StdioAgent::readLines(bool last) {
    // Frame bytes, not QStrings. A partial UTF-8 code point may straddle two reads.
    constexpr qsizetype limit = 32 * 1024 * 1024;
    const auto bytes = process.readAllStandardOutput();
    if (state == Closing || state == Ended)
        return;
    // The existing prefix has already been scanned. Only search newly arrived bytes.
    qsizetype search = buffer.size();
    buffer += bytes;
    if (last && !buffer.isEmpty())
        buffer.append('\n');
    qsizetype start = 0;
    while (state != Closing && state != Ended) {
        const auto end = buffer.indexOf('\n', search);
        if ((end < 0 ? buffer.size() : end) - start > limit) {
            finish(tr("%1 返回的单条消息过大。").arg(name));
            return;
        }
        if (end < 0)
            break;
        const auto line = buffer.mid(start, end - start).trimmed();
        start = end + 1;
        search = start;
        if (line.isEmpty())
            continue;
        const auto doc = QJsonDocument::fromJson(line);
        if (!doc.isObject()) {
            finish(tr("%1 返回了无效的 JSONL 数据。").arg(name));
            return;
        }
        receive(doc.object());
    }
    buffer.remove(0, start);
}

void StdioAgent::ask(const QJsonValue &id, ApprovalCard card, const Object &accept,
                     const Object &decline, const Object &cancel) {
    approvals.enqueue({id, std::move(card), accept, decline, cancel});
    if (approvals.size() == 1)
        showNext();
}

void StdioAgent::showNext() {
    // Only presentation is language-dependent. IDs and all three replies stay unchanged.
    QVariantMap card;
    if (!approvals.isEmpty()) {
        card = approvals.head().render();
        card.insert("canAccept", !approvals.head().accept.isEmpty());
    }
    emit approval(card);
}

void StdioAgent::retranslate() {
    if (!approvals.isEmpty() && (state == Starting || state == Running))
        showNext();
}

void StdioAgent::resolved(const QJsonValue &id) {
    for (int i = 0; i < approvals.size(); ++i) {
        if (approvals.at(i).id == id) {
            approvals.removeAt(i);
            if (i == 0)
                showNext();
            return;
        }
    }
}

void StdioAgent::decide(bool accept) {
    if ((state != Starting && state != Running) || approvals.isEmpty() || (accept && approvals.head().accept.isEmpty()))
        return;
    const auto choice = approvals.dequeue();
    reply(choice.id, accept ? choice.accept : choice.decline);
    showNext();
}

void StdioAgent::interrupt() {
    if (state == Starting || state == Idle) {
        finish({}, true);
    } else if (state == Running) {
        state = Stopping;
        timeout.start(5000);
        if (!approvals.isEmpty()) {
            while (!approvals.isEmpty()) {
                const auto choice = approvals.dequeue();
                reply(choice.id, choice.cancel);
            }
            showNext();
        }
        cancel();
    }
}

void StdioAgent::finish(const QString &error, bool canceled) {
    if (state == Closing || state == Ended)
        return;
    interrupted = canceled || stopping();
    finalError = interrupted ? QString() : error;
    state = Closing;
    timeout.stop();
    if (!approvals.isEmpty()) {
        approvals.clear();
        showNext();
    }
    if (process.state() == QProcess::NotRunning) {
        exited(0);
        return;
    }
    process.closeWriteChannel();
    timeout.start(500);
}

void StdioAgent::exited(int code) {
    if (state == Ended)
        return;
    if (state != Closing) {
        readLines(true);
        if (state != Ended)
            finish(tr("%1 意外退出（%2）。请检查启动参数、登录状态和会话配置。").arg(name).arg(code));
        return;
    }
    timeout.stop();
    state = Ended;
    emit finished(finalError, interrupted);
}
