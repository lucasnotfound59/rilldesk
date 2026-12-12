#include "repository.h"

#include "review.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFutureWatcher>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtConcurrentRun>
#include <algorithm>
#include <atomic>

namespace {
constexpr qsizetype previewBytes = 512 * 1024;
constexpr int previewLines = 6000;
constexpr int maxFiles = 30000;
constexpr qsizetype maxOutput = 16 * 1024 * 1024;

struct Snapshot {
    QString root;
    QString branch;
    QByteArray index;
    QStringList branches;
    QStringList files;
    QVariantList changes;
    QVariantList commits;
};

enum class Action { Scan, Inspect, Stage, Unstage, Commit, Worktree };

struct Request {
    Action action;
    QString path;
    QString mode;
    QVariantMap change;
    QByteArray index;
    bool readOnly() const { return action == Action::Scan || action == Action::Inspect; }
};

struct Result {
    Snapshot snapshot;
    QVariantMap preview;
    QString error;
    QString worktree;
};

struct Failure {
    QString message;
};

struct Output {
    QByteArray bytes;
    int code = 0;
    bool truncated = false;
};

bool localPath(const QString &path) {
    if (path.contains(QChar::Null) || QDir::fromNativeSeparators(path) != path)
        return false;
#ifdef Q_OS_WIN
    if (path.contains(':'))
        return false;
#endif
    for (const auto &part : path.split('/')) {
        if (part.isEmpty() || part == ".." || part == "." || part.compare(".git", Qt::CaseInsensitive) == 0)
            return false;
    }
    return true;
}

// Per-job worker. All Git parsing, path validation, output budgets and filesystem
// reads happen off the GUI thread. No QObject state crosses into this class.
class Project {
public:
    using Stop = std::shared_ptr<std::atomic_bool>;

    Project(const QString &directory, Stop stop)
        : dir(QFileInfo(directory).canonicalFilePath()), canceled(std::move(stop)),
          program(QStandardPaths::findExecutable("git")) {
        if (!QFileInfo(directory).isDir() || QFileInfo(directory).canonicalFilePath().isEmpty())
            throw Failure{Repository::tr("找不到项目目录。")};
    }

    void scan(Snapshot &view);
    QVariantMap inspect(const Request &request);
    QString write(const Request &request, const QString &root);

private:
    struct Options {
        bool allowFailure = false;
        bool write = false;
        bool preview = false;
        QByteArray input;
    };

    Output git(const QStringList &args, const Options &options) const;
    QByteArray read(const QStringList &args) const { return git(args, {}).bytes; }
    QString rootPath() const;
    QString emptyTree() const;
    QByteArray stagedIndex() const;
    QByteArray readFile(const QString &path, qsizetype limit) const;
    void listFiles(Snapshot &view) const;
    void changes(Snapshot &view, const QString &prefix) const;
    void commits(Snapshot &view) const;

    QDir dir;
    Stop canceled;
    QString program;
};

Output Project::git(const QStringList &args, const Options &options) const {
    if (canceled->load())
        throw Failure{};
    if (program.isEmpty())
        throw Failure{Repository::tr("未找到 Git，请检查 PATH。")};

    auto env = QProcessEnvironment::systemEnvironment();
    // An IDE launched from a Git hook must never inherit that hook's target.
    for (auto key : {"GIT_DIR", "GIT_INDEX_FILE", "GIT_COMMON_DIR", "GIT_WORK_TREE",
                     "GIT_OBJECT_DIRECTORY", "GIT_PREFIX", "GIT_EXTERNAL_DIFF", "GIT_GLOB_PATHSPECS",
                     "GIT_NOGLOB_PATHSPECS", "GIT_ICASE_PATHSPECS"})
        env.remove(key);
    env.insert("GIT_TERMINAL_PROMPT", "0");
    env.insert("GIT_NO_LAZY_FETCH", "1");
    env.insert("GIT_ALLOW_PROTOCOL", "");
    env.insert("GIT_LFS_SKIP_SMUDGE", "1");
    if (!options.write)
        env.insert("GIT_OPTIONAL_LOCKS", "0");
    QProcess process;
    process.setWorkingDirectory(dir.absolutePath());
    process.setProcessEnvironment(env);
    process.start(program, QStringList{"--no-pager", "--literal-pathspecs", "-c", "core.fsmonitor=false",
                                       "-c", "color.ui=false", "-c", "core.quotePath=false"} + args);
    if (!process.waitForStarted(5000))
        throw Failure{Repository::tr("无法启动 Git。%1").arg(process.errorString())};
    if (!options.input.isEmpty())
        process.write(options.input);
    process.closeWriteChannel();

    const auto limit = options.preview ? previewBytes : maxOutput;
    QElapsedTimer timer;
    timer.start();
    Output output;
    QByteArray error;
    do {
        process.waitForReadyRead(50);
        output.bytes += process.readAllStandardOutput();
        error = (error + process.readAllStandardError()).right(2048);
        output.truncated = output.bytes.size() > limit;
        const bool timeout = timer.elapsed() > (options.write ? 120000 : 20000);
        if (canceled->load() || timeout || (output.truncated && !options.write)) {
            if (process.state() != QProcess::NotRunning) {
                process.kill();
                process.waitForFinished(2000);
            }
            if (canceled->load())
                throw Failure{};
            if (timeout)
                throw Failure{Repository::tr("Git 操作超时，请刷新后重试。")};
            if (!options.preview)
                throw Failure{Repository::tr("Git 输出过大，请缩小项目范围。")};
            output.bytes.truncate(limit);
            return output;
        }
        output.bytes.truncate(limit);
    } while (process.state() != QProcess::NotRunning);
    output.code = process.exitCode();
    if (process.exitStatus() != QProcess::NormalExit || (output.code && !options.allowFailure)) {
        const auto message = QString::fromUtf8(error).trimmed();
        throw Failure{message.isEmpty() ? Repository::tr("Git 操作失败。") : message};
    }
    return output;
}

QString Project::rootPath() const {
    auto output = git({"rev-parse", "--show-toplevel"}, {.allowFailure = true});
    if (output.code) {
        if (QFileInfo::exists(dir.filePath(".git")))
            throw Failure{Repository::tr("无法读取仓库，请检查 Git 配置与目录权限。")};
        return {};
    }
    if (output.bytes.endsWith('\n'))
        output.bytes.chop(1);
    return QFileInfo(QString::fromUtf8(output.bytes)).canonicalFilePath();
}

QString Project::emptyTree() const {
    // The unborn branch still has separate index and working tree versions.
    // Let Git compute the empty tree ID for both SHA-1 and SHA-256 repositories.
    return QString::fromLatin1(read({"hash-object", "-t", "tree", "--stdin"}).trimmed());
}

QByteArray Project::stagedIndex() const {
    return read({"diff", "--cached", "--raw", "-z", "--no-abbrev", "--no-renames", "--no-ext-diff",
                 "--no-textconv", "--", "."});
}

QByteArray Project::readFile(const QString &path, qsizetype limit) const {
    // Prefix the directory explicitly. On Unix a literal name starting with
    // ':' is a valid Git path, but QDir::filePath treats it as a Qt resource.
    const QFileInfo info(dir.absolutePath() + '/' + path);
    if (!localPath(path) || !info.isFile() || info.isSymLink()
        || !localPath(dir.relativeFilePath(info.canonicalFilePath())))
        throw Failure{Repository::tr("只能预览项目内的普通文件。")};
    QFile file(info.filePath());
    if (!file.open(QIODevice::ReadOnly))
        throw Failure{file.errorString()};
    return file.read(limit);
}

void Project::listFiles(Snapshot &view) const {
    if (!view.root.isEmpty()) {
        const auto paths = read({"ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", "."});
        for (const auto &raw : paths.split('\0')) {
            if (canceled->load())
                throw Failure{};
            if (raw.isEmpty() || !raw.isValidUtf8())
                continue;
            const auto path = QString::fromUtf8(raw);
            if (localPath(path) && QFileInfo(dir.absolutePath() + '/' + path).isFile())
                view.files.append(path);
            if (view.files.size() >= maxFiles)
                break;
        }
        view.files.removeDuplicates();
    } else {
        // Ordinary folders are usable even without Git. Never follow directory links.
        QStringList pending{dir.absolutePath()};
        while (!pending.isEmpty() && view.files.size() < maxFiles && !canceled->load()) {
            const QDir folder(pending.takeLast());
            for (const auto &entry : folder.entryInfoList(QDir::Files | QDir::Dirs | QDir::Hidden |
                                                           QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::NoSort)) {
                if (entry.fileName().compare(".git", Qt::CaseInsensitive) == 0)
                    continue;
                if (entry.isDir())
                    pending.append(entry.filePath());
                else if (entry.isFile())
                    view.files.append(dir.relativeFilePath(entry.filePath()));
                if (view.files.size() >= maxFiles || canceled->load())
                    break;
            }
        }
    }
    view.files.sort();
}

static QString field(const QByteArray &line, int count) {
    qsizetype offset = 0;
    for (int i = 0; i < count; ++i) {
        offset = line.indexOf(' ', offset) + 1;
        if (!offset)
            return {};
    }
    return QString::fromUtf8(line.mid(offset));
}

static const QStringList diffFlags{"--no-ext-diff", "--no-textconv", "--no-color", "--relative",
                                   "--find-renames", "--src-prefix=a/", "--dst-prefix=b/"};

void Project::changes(Snapshot &view, const QString &prefix) const {
    const auto records = read({"status", "--porcelain=v2", "-z", "--branch", "--no-ahead-behind",
                               "--untracked-files=all", "--renames", "--", "."}).split('\0');
    QString head;
    QMap<QString, QVariantMap> byPath;
    for (int i = 0; i < records.size(); ++i) {
        const auto &record = records[i];
        if (record.startsWith("# branch.head ")) {
            view.branch = QString::fromUtf8(record.mid(14));
            continue;
        }
        if (record.startsWith("# branch.oid ")) {
            head = QString::fromUtf8(record.mid(13));
            continue;
        }
        if (record.isEmpty() || !QByteArrayLiteral("12u?").contains(record[0]))
            continue;
        if (!record.isValidUtf8())
            throw Failure{Repository::tr("Git 文件名不是有效的 UTF-8，无法读取变更。")};
        const bool untracked = record[0] == '?';
        const bool conflict = record[0] == 'u';
        const bool renamed = record[0] == '2';
        const auto rawPath = field(record, untracked ? 1 : conflict ? 10 : renamed ? 9 : 8);
        const auto old = renamed && i + 1 < records.size() ? QString::fromUtf8(records[++i]) : QString();
        const auto path = rawPath.mid(prefix.size());
        if (!rawPath.startsWith(prefix) || !localPath(path))
            continue;
        const auto xy = record.mid(2, 2);
        const bool staged = !untracked && !conflict && xy[0] != '.';
        auto &file = byPath[path];
        if (byPath.size() > maxFiles)
            throw Failure{Repository::tr("变更文件超过 %1 个，请缩小项目范围。").arg(maxFiles)};
        file["path"] = path;
        file["name"] = QFileInfo(path).fileName();
        file["status"] = untracked ? "?" : conflict ? "U" : QString::fromLatin1(staged ? xy.left(1) : xy.right(1));
        file["staged"] = staged || file.value("staged").toBool();
        file["unstaged"] = untracked || conflict || xy[1] != '.';
        file["added"] = 0;
        file["removed"] = 0;
        file["binary"] = false;
        if (renamed && old.startsWith(prefix) && localPath(old.mid(prefix.size())))
            file["oldPath"] = old.mid(prefix.size());
    }

    if (view.branch == "(detached)")
        view.branch = head.left(8);
    view.branches = QString::fromUtf8(read({"for-each-ref", "--format=%(refname:strip=2)", "refs/heads"}))
                        .split('\n', Qt::SkipEmptyParts);
    if (head == "(initial)" && !view.branches.contains(view.branch))
        view.branches.prepend(view.branch);

    if (byPath.isEmpty())
        return;
    // -z puts the two paths of a rename in separate records. Tabs and newlines
    // in ordinary paths must survive both status and numstat parsing.
    const auto numbers = read(QStringList{"diff", "--numstat", "-z"} + diffFlags +
                              QStringList{head == "(initial)" ? emptyTree() : "HEAD", "--", "."}).split('\0');
    for (int i = 0; i < numbers.size(); ++i) {
        const auto &entry = numbers[i];
        const auto first = entry.indexOf('\t');
        const auto second = entry.indexOf('\t', first + 1);
        if (first < 0 || second < 0)
            continue;
        auto raw = entry.mid(second + 1);
        if (raw.isEmpty() && i + 2 < numbers.size()) {
            i += 2;
            raw = numbers[i];
        }
        auto it = byPath.find(QString::fromUtf8(raw));
        if (it == byPath.end())
            continue;
        (*it)["added"] = entry.left(first).toInt();
        (*it)["removed"] = entry.mid(first + 1, second - first - 1).toInt();
        (*it)["binary"] = entry.startsWith('-');
    }

    bool hasStaged = false;
    qsizetype budget = maxOutput;
    for (auto it = byPath.begin(); it != byPath.end(); ++it) {
        auto &file = it.value();
        hasStaged |= file.value("staged").toBool();
        if (file["status"] == "?") {
            file["truncated"] = true;
            if (budget > 0 && !canceled->load()) {
                try {
                    const auto bytes = readFile(it.key(), std::min(previewBytes, budget) + 1);
                    budget -= bytes.size();
                    const bool binary = bytes.contains('\0');
                    file["binary"] = binary;
                    file["truncated"] = bytes.size() > previewBytes || budget < 0;
                    if (!binary)
                        file["added"] = bytes.count('\n') + (!bytes.isEmpty() && !bytes.endsWith('\n'));
                } catch (const Failure &) {
                    // A removed or unreadable file does not invalidate other changes.
                }
            }
        }
        view.changes.append(file);
    }
    // An agent or another Git client may change the index while a commit
    // dialog is open. Retain the object IDs the user is currently reviewing.
    if (hasStaged && view.root == dir.absolutePath())
        view.index = stagedIndex();
}

void Project::commits(Snapshot &view) const {
    if (git({"rev-parse", "--verify", "--quiet", "HEAD"}, {.allowFailure = true}).code)
        return;
    const auto log = read({"log", "-n", "80", "-z", "--no-show-signature", "--encoding=UTF-8",
                           "--format=%H%x00%h%x00%s%x00%an%x00%as", "--", "."}).split('\0');
    for (int i = 0; i + 4 < log.size(); i += 5) {
        view.commits << QVariantMap{{"id", QString::fromLatin1(log[i])}, {"shortId", QString::fromLatin1(log[i + 1])},
                                    {"subject", QString::fromUtf8(log[i + 2])}, {"author", QString::fromUtf8(log[i + 3])},
                                    {"date", QString::fromUtf8(log[i + 4])}};
    }
}

void Project::scan(Snapshot &view) {
    if (!program.isEmpty())
        view.root = rootPath();
    listFiles(view);
    if (!view.root.isEmpty()) {
        QString prefix = QDir(view.root).relativeFilePath(dir.absolutePath());
        prefix = prefix == "." ? QString() : prefix + '/';
        changes(view, prefix);
        commits(view);
    } else if (program.isEmpty()) {
        throw Failure{Repository::tr("未找到 Git，请检查 PATH。")};
    }
    if (view.files.size() >= maxFiles)
        throw Failure{Repository::tr("项目过大，仅显示前 %1 个文件。").arg(maxFiles)};
}

static void limitLines(QByteArray &bytes, bool &truncated) {
    qsizetype i = -1;
    for (int line = 0; line < previewLines; ++line) {
        i = bytes.indexOf('\n', i + 1);
        if (i < 0)
            return;
    }
    if (i + 1 < bytes.size()) {
        truncated = true;
        bytes.truncate(i + 1);
    }
}

static QString newFilePatch(const QString &path, const QByteArray &bytes, bool binary) {
    auto quoted = [&path](const QString &prefix) {
        QString name = prefix + path;
        if (name.contains(QRegularExpression(R"(["\\\n\t\r])"))) {
            name.replace("\\", "\\\\").replace("\"", "\\\"").replace("\t", "\\t");
            name.replace("\n", "\\n").replace("\r", "\\r");
            name = '"' + name + '"';
        }
        return name;
    };
    const auto destination = quoted("b/");
    QString patch = "diff --git " + quoted("a/") + " " + destination + "\nnew file mode 100644\n";
    if (binary)
        return patch + "Binary files /dev/null and " + destination + " differ\n";
    if (bytes.isEmpty())
        return patch;
    auto lines = QString::fromUtf8(bytes).split('\n');
    if (bytes.endsWith('\n'))
        lines.removeLast();
    patch += "--- /dev/null\n+++ " + destination + "\n@@ -0,0 +1," + QString::number(lines.size()) + " @@\n";
    patch += "+" + lines.join("\n+") + "\n";
    if (!bytes.endsWith('\n'))
        patch += "\\ No newline at end of file\n";
    return patch;
}

QVariantMap Project::inspect(const Request &request) {
    const auto &path = request.path;
    const auto &mode = request.mode;
    const bool commit = mode == "commit";
    static const QRegularExpression hash("^(?:[a-f0-9]{40}|[a-f0-9]{64})$");
    if (commit ? !hash.match(path).hasMatch() : !localPath(path))
        throw Failure{Repository::tr("无法预览此路径或提交。")};

    QString text;
    bool binary = false;
    bool truncated = false;
    const bool newFile = request.change.value("status") == "?" && (mode == "diff" || mode == "unstaged");
    if (mode == "file" || newFile) {
        auto bytes = readFile(path, previewBytes + 1);
        truncated = bytes.size() > previewBytes;
        bytes.truncate(previewBytes);
        binary = bytes.contains('\0');
        limitLines(bytes, truncated);
        if (newFile)
            text = newFilePatch(path, bytes, binary);
        else if (!binary)
            text = QString::fromUtf8(bytes);
    } else {
        QStringList args;
        if (commit) {
            args = QStringList{"show", "--pretty=format:", "--no-show-signature", "--diff-merges=first-parent"}
                 + diffFlags + QStringList{path, "--", "."};
        } else {
            args = QStringList{"diff"} + diffFlags;
            if (mode == "staged")
                args << "--cached";
            else if (mode == "diff")
                args << (git({"rev-parse", "--verify", "--quiet", "HEAD"}, {.allowFailure = true}).code
                             ? emptyTree() : "HEAD");
            else if (mode != "unstaged")
                throw Failure{Repository::tr("不支持此预览方式。")};
            args << "--" << path;
            const auto oldPath = request.change.value("oldPath").toString();
            if (!oldPath.isEmpty())
                args << oldPath;
        }
        auto output = git(args, {.preview = true});
        truncated = output.truncated;
        limitLines(output.bytes, truncated);
        text = QString::fromUtf8(output.bytes);
        binary = output.bytes.contains("\nBinary files ");
    }
    const auto files = mode == "file" ? QVariantList{} : Review::files(text);
    const auto lines = files.isEmpty() ? QVariantList{} : files.front().toMap().value("lines").toList();
    return {{"text", text}, {"truncated", truncated}, {"binary", binary}, {"files", files}, {"lines", lines}};
}

QString Project::write(const Request &request, const QString &root) {
    if (root.isEmpty() || rootPath() != root)
        throw Failure{Repository::tr("仓库已更改，请刷新后重试。")};

    if (request.action == Action::Worktree) {
        const QString branch = request.path;
        if (branch.isEmpty() || branch.startsWith('-') || branch.contains("@{") || branch.contains(QChar::Null)
            || git({"check-ref-format", "--branch", branch}, {.allowFailure = true}).code)
            throw Failure{Repository::tr("无效的 Git 分支名称。")};
        QString suffix = branch;
        suffix.replace('/', '-');
        const QFileInfo project(root);
        const auto target = project.dir().absoluteFilePath(project.fileName() + "-" + suffix);
        if (project.isRoot() || QFileInfo::exists(target) || QFileInfo(target).isSymLink())
            throw Failure{Repository::tr("请为工作树选择其他分支，目标路径不可用。%1").arg(target)};

        QStringList args{"worktree", "add", "--no-guess-remote"};
        if (git({"show-ref", "--quiet", "--verify", "refs/heads/" + branch}, {.allowFailure = true}).code)
            args << "--no-track" << "-b" << branch << "--" << target << "HEAD";
        else
            args << "--" << target << branch;
        git(args, {.write = true});
        return target;
    }

    if (request.action == Action::Commit) {
        if (dir.absolutePath() != root)
            throw Failure{Repository::tr("请打开 Git 根目录后再提交，以确认全部暂存内容。")};
        const auto message = request.path.trimmed();
        if (message.isEmpty() || message.contains(QChar::Null))
            throw Failure{Repository::tr("请输入有效的提交说明。")};
        if (request.index.isEmpty() || request.index != stagedIndex())
            throw Failure{Repository::tr("暂存区为空或已更改，请刷新并确认后再提交。")};
        // Never fall back to an unsigned commit if the user's signer is unavailable.
        git({"-c", "gpg.format=openpgp", "commit", "-S", "--file=-"},
            {.write = true, .input = message.toUtf8()});
        return {};
    }

    if (!localPath(request.path) || request.change.isEmpty())
        throw Failure{Repository::tr("文件已不在变更列表中，请刷新。")};
    QStringList args;
    if (request.action == Action::Stage) {
        args = {"add", "--", request.path};
    } else {
        if (git({"rev-parse", "--verify", "--quiet", "HEAD"}, {.allowFailure = true}).code)
            args = {"rm", "--cached", "--", request.path};
        else
            args = {"restore", "--staged", "--", request.path};
        const auto oldPath = request.change.value("oldPath").toString();
        if (!oldPath.isEmpty())
            args << oldPath;
    }
    git(args, {.write = true});
    return {};
}

Result run(const QString &directory, const QString &root, const Request &request, Project::Stop stop) {
    Result result;
    try {
        Project project(directory, std::move(stop));
        if (request.action == Action::Scan)
            project.scan(result.snapshot);
        else if (request.action == Action::Inspect)
            result.preview = project.inspect(request);
        else
            result.worktree = project.write(request, root);
    } catch (const Failure &failure) {
        result.error = failure.message;
    }
    return result;
}
} // namespace

// Serialize writes with scans. Repeated refreshes and fast file selections only
// require one pending scan and the most recent selection, never a queue of diffs.
struct Repository::State {
    explicit State(Repository &owner) : owner(owner) {
        connect(&future, &QFutureWatcher<Result>::finished, &owner, [this] { finish(); });
    }
    ~State() { cancelRead(); }

    void cancelRead() {
        if (active && current.readOnly())
            canceled->store(true);
    }

    QVariantMap change(const QString &path) const {
        for (const auto &entry : view.changes) {
            auto value = entry.toMap();
            if (value.value("path") == path)
                return value;
        }
        return {};
    }

    void start(Request request) {
        const bool wasActive = active;
        active = true;
        source = generation;
        sourceDirectory = directory;
        current = std::move(request);
        canceled = std::make_shared<std::atomic_bool>(false);
        future.setFuture(QtConcurrent::run(run, directory, view.root, current, canceled));
        if (!wasActive)
            emit owner.busyChanged();
    }

    void advance() {
        if (scanPending) {
            scanPending = false;
            start({Action::Scan});
        } else if (inspectPending) {
            inspectPending = false;
            start({Action::Inspect, path, mode, change(path)});
        } else if (active) {
            active = false;
            emit owner.busyChanged();
        }
    }

    void finish() {
        const auto result = future.result();
        if (source == generation && !canceled->load()) {
            if (current.action == Action::Scan) {
                view = result.snapshot;
                error = result.error;
                emit owner.updated();
            } else if (current.action == Action::Inspect) {
                preview = result.preview;
                preview["path"] = path;
                preview["mode"] = mode;
                preview["error"] = result.error;
                emit owner.previewChanged();
            } else if (!result.error.isEmpty()) {
                error = result.error;
                emit owner.updated();
                emit owner.notice(error);
            } else {
                owner.refresh();
                if (current.action == Action::Commit) {
                    emit owner.committed();
                    emit owner.notice(Repository::tr("已签名并提交暂存的变更。"));
                }
            }
        } else if (!current.readOnly() && result.worktree.isEmpty()) {
            const auto message = result.error.isEmpty()
                ? Repository::tr("已完成原项目的 Git 操作。") : result.error;
            emit owner.notice(message);
        }
        if (!result.worktree.isEmpty())
            emit owner.worktreeCreated(result.worktree, sourceDirectory);
        advance();
    }

    void write(Action action, const QString &argument) {
        if (active || view.root.isEmpty()) {
            emit owner.notice(active ? Repository::tr("请等待当前 Git 操作完成。")
                                     : Repository::tr("当前目录不是 Git 工作树。"));
            return;
        }
        start({action, argument, {}, change(argument), view.index});
    }

    Repository &owner;
    Snapshot view;
    QString directory, sourceDirectory, error, path, mode;
    QVariantMap preview;
    QFutureWatcher<Result> future;
    Project::Stop canceled;
    Request current{Action::Scan};
    quint64 generation = 0, source = 0;
    bool active = false, scanPending = false, inspectPending = false;
};

Repository::Repository(QObject *parent) : QObject(parent), state(std::make_unique<State>(*this)) {}
Repository::~Repository() = default;
QString Repository::directory() const { return state->directory; }
bool Repository::isGit() const { return !state->view.root.isEmpty(); }
QString Repository::branch() const { return state->view.branch; }
QStringList Repository::branches() const { return state->view.branches; }
QStringList Repository::files() const { return state->view.files; }
QVariantList Repository::changes() const { return state->view.changes; }
QVariantList Repository::commits() const { return state->view.commits; }
QString Repository::error() const { return state->error; }
bool Repository::busy() const { return state->active; }
QVariantMap Repository::preview() const { return state->preview; }

void Repository::open(const QString &directory) {
    if (state->directory == directory) {
        refresh();
        return;
    }
    ++state->generation;
    state->cancelRead();
    state->directory = directory;
    state->error.clear();
    state->view = {};
    state->scanPending = false;
    inspect({}, {});
    emit updated();
    refresh();
}

void Repository::refresh() {
    if (state->directory.isEmpty())
        return;
    state->scanPending = true;
    state->inspectPending = !state->path.isEmpty();
    if (!state->active)
        state->advance();
}

void Repository::inspect(const QString &path, const QString &mode) {
    if (state->current.action == Action::Inspect)
        state->cancelRead();
    state->path = path;
    state->mode = mode;
    state->inspectPending = !path.isEmpty() && !state->directory.isEmpty();
    state->preview.clear();
    emit previewChanged();
    if (!state->active)
        state->advance();
}

void Repository::setStaged(const QString &path, bool staged) {
    state->write(staged ? Action::Stage : Action::Unstage, path);
}

void Repository::commit(const QString &message) {
    state->write(Action::Commit, message);
}

void Repository::createWorktree(const QString &branch) {
    state->write(Action::Worktree, branch);
}
