#include "workbench.h"
#include "codex.h"
#include "demo.h"
#include "review.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QTextDocument>

static qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }

static QString relativeTime(qint64 stamp) {
    const auto minutes = (now() - stamp) / 60000;
    if (minutes < 1)
        return "刚刚";
    if (minutes < 60)
        return QString::number(minutes) + " 分钟";
    if (minutes < 1440)
        return QString::number(minutes / 60) + " 小时";
    if (minutes < 2880)
        return "昨天";
    return QDateTime::fromMSecsSinceEpoch(stamp).toString("MM/dd");
}

Workbench::Workbench(const QString &database, QObject *parent)
    : QObject(parent), store(database), timeline(store), ephemeral(database == ":memory:") {
    draftTimer.setSingleShot(true);
    connect(&draftTimer, &QTimer::timeout, this, &Workbench::persistDraft);
    updateTimer.setSingleShot(true);
    connect(&updateTimer, &QTimer::timeout, this, &Workbench::flush);
    connect(&dateTimer, &QTimer::timeout, this, &Workbench::projectsChanged);
    dateTimer.start(60000);
    if (!ephemeral)
        select(settings.value("active").toLongLong());
    if (!active) {
        auto first = store.query("SELECT id FROM sessions ORDER BY updated DESC, id LIMIT 1");
        if (first.next())
            select(first.value(0).toLongLong());
    }
}

Workbench::~Workbench() {
    if (draftTimer.isActive())
        persistDraft();
    flush();
    for (auto &run : runs) {
        run.adapter->disconnect(this);
        delete run.adapter;
    }
}

QString Workbench::executable() const {
    return ephemeral ? demoExecutable : settings.value("codexPath").toString();
}

void Workbench::setExecutable(const QString &program) {
    const auto path = QDir::fromNativeSeparators(program.trimmed());
    if (ephemeral)
        demoExecutable = path;
    else
        settings.setValue("codexPath", path);
    emit executableChanged();
}

QVariantList Workbench::projects() const {
    QVariantList list;
    auto projects = store.query("SELECT id,name,path,demo FROM projects ORDER BY demo, id");
    while (projects.next()) {
        const auto project = projects.value(0);
        QVariantList sessions;
        auto q = store.query("SELECT id,title,agent,updated,examplePending FROM sessions "
                             "WHERE project=? ORDER BY updated DESC,id DESC", {project});
        while (q.next()) {
            const qint64 id = q.value(0).toLongLong();
            const auto it = runs.constFind(id);
            const bool waiting = q.value(4).toBool() || (it != runs.cend() && !it->approval.isEmpty());
            sessions << QVariantMap{{"id", id}, {"title", q.value(1)}, {"agent", q.value(2)},
                                    {"updated", relativeTime(q.value(3).toLongLong())},
                                    {"busy", it != runs.cend()}, {"waiting", waiting}};
        }
        list << QVariantMap{{"id", project}, {"name", projects.value(1)}, {"path", projects.value(2)},
                            {"demo", projects.value(3).toBool()}, {"sessions", sessions}};
    }
    return list;
}

QVariantMap Workbench::current() const {
    auto q = store.query("SELECT s.title,s.agent,p.id,p.name,p.path,p.demo,s.model,s.writable,s.examplePending"
                         " FROM sessions s JOIN projects p ON p.id=s.project WHERE s.id=?", {active});
    if (!q.next())
        return {};
    const auto it = runs.constFind(active);
    const bool busy = it != runs.cend();
    const auto approval = q.value(8).toBool() ? Demo::testRequest() : busy ? it->approval : QVariantMap{};
    return {{"id", active}, {"title", q.value(0)}, {"agent", q.value(1)}, {"project", q.value(2)},
            {"name", q.value(3)}, {"path", q.value(4)}, {"demo", q.value(5).toBool()},
            {"draft", draft}, {"model", q.value(6).toString()}, {"writable", q.value(7).toBool()},
            {"busy", busy}, {"stopping", busy && it->stopping}, {"approval", approval},
            {"waiting", !approval.isEmpty()}};
}

void Workbench::select(qint64 session) {
    if (draftTimer.isActive())
        persistDraft();
    auto q = store.query("SELECT patch,draft FROM sessions WHERE id=?", {session});
    if (!q.next())
        return;
    flush();
    active = session;
    draft = q.value(1).toString();
    if (!ephemeral)
        settings.setValue("active", active);
    files = Review::files(q.value(0).toString());
    emit currentChanged();
    emit changesChanged();
    timeline.select(active);
    emit selected();
}

void Workbench::newSession(qint64 project, const QString &agent) {
    auto q = store.query("SELECT demo FROM projects WHERE id=?", {project});
    if (!q.next())
        return;
    const auto name = q.value(0).toBool() && (agent == "Pi" || agent == "ACP") ? agent : QStringLiteral("Codex");
    select(store.addSession(project, "新会话", name, now()));
    emit projectsChanged();
}

void Workbench::openProject(const QUrl &folder) {
    const QFileInfo info(folder.toLocalFile());
    if (!folder.isLocalFile() || !info.isDir()) {
        emit notice("请选择一个可用的本地文件夹");
        return;
    }
    const QString path = info.canonicalFilePath();
    auto exists = store.query("SELECT id FROM projects WHERE path=?", {path});
    if (exists.next()) {
        auto q = store.query("SELECT id FROM sessions WHERE project=? ORDER BY updated DESC,id DESC LIMIT 1",
                             {exists.value(0)});
        if (q.next()) {
            select(q.value(0).toLongLong());
            return;
        }
    }
    const QString label = info.fileName().isEmpty() ? path : info.fileName();
    newSession(store.addProject(label, path, false), "Codex");
}

void Workbench::rename(const QString &title) {
    if (title.simplified().isEmpty())
        return;
    store.query("UPDATE sessions SET title=? WHERE id=?", {title.simplified().left(96), active});
    refresh(active);
}

void Workbench::saveDraft(const QString &text) {
    if (draft == text)
        return;
    draft = text;
    draftTimer.start(350);
}

void Workbench::persistDraft() {
    draftTimer.stop();
    store.query("UPDATE sessions SET draft=? WHERE id=?", {draft, active});
}

void Workbench::configure(const QString &model, bool writable) {
    if (runs.contains(active))
        return;
    store.query("UPDATE sessions SET model=?,writable=? WHERE id=?", {model.trimmed(), writable, active});
    emit currentChanged();
}

void Workbench::refresh(qint64 session) {
    if (session == active)
        emit currentChanged();
    emit projectsChanged();
}

Message Workbench::append(qint64 session, const QString &kind, const QString &body,
                          const QString &details, const QString &state) {
    const auto msg = store.addMessage(session, kind, body, details, state);
    if (session == active)
        timeline.append(msg);
    return msg;
}

void Workbench::flush() {
    for (auto it = runs.begin(); it != runs.end(); ++it) {
        for (const auto &key : std::as_const(it->dirty)) {
            const auto &msg = it->items[key];
            store.updateMessage(msg);
            if (active == it.key())
                timeline.change(msg);
        }
        it->dirty.clear();
    }
}

Agent *Workbench::begin(qint64 session, bool demo, const QString &agentName) {
    Agent *adapter = demo ? static_cast<Agent *>(new Demo(agentName, this)) : new Codex(executable(), this);
    runs[session].adapter = adapter;
    connect(adapter, &Agent::threadReady, this, [this, session](const QString &id) {
        store.query("UPDATE sessions SET thread=? WHERE id=?", {id, session});
    });
    connect(adapter, &Agent::assistant, this, [this, session](const QString &id, const QString &text, bool done) {
        auto &run = runs[session];
        const auto key = "message/" + id;
        if (!run.items.contains(key)) {
            if (text.isEmpty())
                return;
            run.items[key] = append(session, "assistant", text, {}, done ? "completed" : "running");
        } else {
            auto &msg = run.items[key];
            if (!done)
                msg.body += text;
            else if (!text.isEmpty())
                msg.body = text;
            if (done)
                msg.state = "completed";
            run.dirty.insert(key);
            if (!updateTimer.isActive())
                updateTimer.start(50);
        }
    });
    connect(adapter, &Agent::activity, this, [this, session](const QString &id, const QString &kind,
            const QString &label, const QString &details, const QString &state) {
        auto &run = runs[session];
        if (!run.items.contains(id) || id.isEmpty()) {
            run.items[id] = append(session, kind, label, details, state);
        } else {
            auto &item = run.items[id];
            item.body = label;
            item.details = details;
            item.state = state;
            run.dirty.insert(id);
            flush();
        }
    });
    connect(adapter, &Agent::diff, this, [this, session](const QString &patch) {
        store.query("UPDATE sessions SET patch=? WHERE id=?", {patch, session});
        if (session == active) {
            files = Review::files(patch);
            emit changesChanged();
        }
    });
    connect(adapter, &Agent::approval, this, [this, session](const QVariantMap &approval) {
        runs[session].approval = approval;
        refresh(session);
    });
    connect(adapter, &Agent::finished, this, [this, session](const QString &error, bool stopped) {
        complete(session, error, stopped);
    });
    refresh(session);
    return adapter;
}

bool Workbench::send(const QString &text) {
    const auto prompt = text.trimmed();
    const auto info = current();
    if (prompt.isEmpty() || runs.contains(active) || info.value("waiting").toBool())
        return false;
    auto q = store.query("SELECT thread FROM sessions WHERE id=?", {active});
    if (!q.next())
        return false;
    const Turn turn{info.value("path").toString(), q.value(0).toString(), prompt,
                    info.value("model").toString(), info.value("writable").toBool()};
    if (timeline.rowCount() == 0 && info.value("title") == "新会话")
        rename(prompt.simplified().left(24));
    draftTimer.stop();
    draft.clear();
    store.query("UPDATE sessions SET updated=?,draft=NULL WHERE id=?", {now(), active});
    append(active, "user", prompt);
    auto *agent = begin(active, info.value("demo").toBool(), info.value("agent").toString());
    agent->start(turn);
    return true;
}

void Workbench::complete(qint64 session, const QString &error, bool stopped) {
    auto &run = runs[session];
    for (auto it = run.items.begin(); it != run.items.end(); ++it) {
        if (it->state == "running") {
            it->state = stopped ? "interrupted" : error.isEmpty() ? "completed" : "failed";
            run.dirty.insert(it.key());
        }
    }
    flush();
    runs.take(session).adapter->deleteLater();
    if (!error.isEmpty())
        append(session, "error", error);
    else if (stopped)
        append(session, "info", "已停止生成");
    store.query("UPDATE sessions SET updated=? WHERE id=?", {now(), session});
    refresh(session);
}

void Workbench::stop() {
    if (!runs.contains(active) || runs[active].stopping)
        return;
    runs[active].stopping = true;
    emit currentChanged();
    runs[active].adapter->interrupt();
}

void Workbench::decide(bool accepted) {
    const auto info = current();
    if (!info.value("waiting").toBool() || info.value("stopping").toBool())
        return;
    const auto approval = info.value("approval").toMap();
    if (accepted && !approval.value("canAccept", true).toBool())
        return;
    const auto detail = approval.value("detail").toString();
    append(active, "approval", accepted ? "已允许本次请求" : "已拒绝请求", detail,
           accepted ? "completed" : "declined");
    if (!runs.contains(active)) {
        if (!info.value("demo").toBool())
            return;
        store.query("UPDATE sessions SET examplePending=0 WHERE id=?", {active});
        begin(active, true, info.value("agent").toString());
    }
    runs[active].adapter->decide(accepted);
}

void Workbench::copy(const QString &text) {
    QGuiApplication::clipboard()->setText(text);
    emit notice("已复制到剪贴板");
}

QString Workbench::highlight(const QString &line) const {
    return Review::highlight(line);
}

QString Workbench::markdown(const QString &text) const {
    QTextDocument doc;
    QFont base("Inter");
    base.setPixelSize(15);
    doc.setDefaultFont(base);
    doc.setMarkdown(text, QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) | QTextDocument::MarkdownNoHTML);
    // Keep model-provided image URLs from being loaded by the view.
    auto html = doc.toHtml();
    static const QRegularExpression image("<img\\s[^>]*>");
    html.remove(image);
    html.replace("<p style=\"", "<p style=\"line-height:135%; ");
    return html;
}
