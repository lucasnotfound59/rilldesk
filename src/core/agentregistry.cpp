#include "agentregistry.h"
#include "agents/acp/acp.h"
#include "agents/codex/codex.h"
#include "agents/pi/pi.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace {
QString findProgram(QString name) {
#ifdef Q_OS_WIN
    // QProcess does not run cmd.exe wrappers. Prefer a native launcher if installed.
    name += ".exe";
#endif
    // Do not let an empty or relative PATH entry select a program from a project.
    QStringList paths;
    for (const auto &path : qEnvironmentVariable("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts)) {
        if (QDir::isAbsolutePath(path))
            paths << path;
    }
    return paths.isEmpty() ? QString() : QStandardPaths::findExecutable(name, paths);
}

bool validArguments(QString arguments) {
    // QProcess::splitCommand treats three consecutive double quotes as a literal quote.
    return !arguments.contains(QChar::Null) && arguments.remove("\"\"\"").count('"') % 2 == 0;
}

class Unavailable final : public Agent {
public:
    Unavailable(QString reason, QObject *parent) : Agent(parent), reason(std::move(reason)) {}
    void start(const Turn &) override { emit finished(reason, false); }
    void interrupt() override {}
    void decide(bool) override {}

private:
    QString reason;
};
}

QVariantMap AgentRegistry::describe(const QString &name, const QString &executable, const QString &arguments) {
    const bool known = name == "Codex" || name == "Pi" || name == "ACP";
    const bool acp = name == "ACP";
    const QString program = known && executable.isEmpty() ? findProgram(acp ? "acp-agent" : name.toLower()) : executable;
    const QFileInfo file(program);
    const QString suffix = file.suffix().toLower();
    const bool script = suffix == "js" || suffix == "mjs" || suffix == "cjs";
    const QString interpreter = script ? findProgram("node") : QString();
    QString error;
    if (!known) {
        error = QCoreApplication::translate("AgentRegistry", "未知的智能体 %1。").arg(name);
    } else if (program.isEmpty()) {
        error = QCoreApplication::translate("AgentRegistry", "找不到 %1。请安装对应的 CLI，或在设置中指定完整路径。").arg(name);
    } else if (!file.isAbsolute() || program.contains(QChar::Null) || !file.isFile()
               || !(script ? file.isReadable() : file.isExecutable())) {
        error = QCoreApplication::translate("AgentRegistry", "无法启动 %1。请在设置中指定可执行文件的完整路径。").arg(name);
    } else if (script && interpreter.isEmpty()) {
        error = QCoreApplication::translate("AgentRegistry", "运行 %1 的脚本需要 PATH 中的 Node.js。").arg(name);
#ifdef Q_OS_WIN
    } else if (!script && suffix != "exe") {
        error = QCoreApplication::translate("AgentRegistry", "请指定 %1 的 .exe 文件或 JavaScript 入口脚本。").arg(name);
#endif
    } else if (!arguments.isEmpty() && !acp) {
        error = QCoreApplication::translate("AgentRegistry", "只有 ACP 支持自定义启动参数。");
    } else if (!validArguments(arguments)) {
        error = QCoreApplication::translate("AgentRegistry", "请检查 ACP 参数中的双引号或无效字符。");
    }
    return {{"name", name}, {"executable", program}, {"interpreter", interpreter},
            {"available", error.isEmpty()}, {"error", error},
            {"supportsReadOnly", known && !acp}, {"supportsModel", known}, {"supportsEffort", known && !acp}};
}

Agent *AgentRegistry::create(const QString &name, const QString &executable, const QString &arguments, QObject *parent) {
    if (name == "Codex" && arguments.isEmpty())
        return new Codex(executable, parent);
    if (name == "Pi" && arguments.isEmpty())
        return new Pi(executable, parent);
    if (name == "ACP" && validArguments(arguments))
        return new Acp(executable, QProcess::splitCommand(arguments), parent);
    return new Unavailable(describe(name, executable, arguments)["error"].toString(), parent);
}
