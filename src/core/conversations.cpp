#include "conversations.h"
#include "agents/demo/demo.h"

Conversations::Conversations(Store &store) : store(store), timeline(store) {
    updateTimer.setSingleShot(true);
    updateTimer.setInterval(50);
    connect(&updateTimer, &QTimer::timeout, this, &Conversations::flush);
    patchTimer.setSingleShot(true);
    patchTimer.setInterval(300);
    connect(&patchTimer, &QTimer::timeout, this, &Conversations::savePatches);
}

Conversations::~Conversations() {
    flush();
    savePatches();
    for (auto &run : runs) {
        run.adapter->disconnect(this);
        delete run.adapter;
    }
}

void Conversations::select(qint64 session, qint64 match, int offset) {
    flush();
    active = session;
    timeline.select(active, match, offset);
}

QVariantMap Conversations::approval(qint64 id) const {
    const auto it = runs.constFind(id);
    if (it == runs.cend() || it->approval.isEmpty())
        return {};
    if (qobject_cast<Demo *>(it->adapter))
        return Demo::testRequest();
    return it->approval;
}

void Conversations::append(qint64 session, const Message &message) {
    if (session == active)
        timeline.append(message);
}

void Conversations::update(qint64 session, const QString &id, const QString &kind, const QString &body,
                           const QString &details, const QString &state, bool delta) {
    auto &run = runs[session];
    auto existing = run.items.find(id);
    if (existing == run.items.end()) {
        if (kind == "assistant" && body.isEmpty())
            return;
        auto message = store.addMessage(session, kind, body, details, state);
        run.items.insert(id, message);
        append(session, message);
        return;
    }
    if (delta)
        existing->body += body;
    else if (!body.isEmpty())
        existing->body = body;
    existing->state = state;
    existing->details = details;
    run.dirty.insert(id);
    if (!updateTimer.isActive())
        updateTimer.start();
}

void Conversations::flush() {
    updateTimer.stop();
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

void Conversations::savePatches() {
    patchTimer.stop();
    for (auto it = runs.begin(); it != runs.end(); ++it) {
        if (!it->pendingPatch)
            continue;
        const auto patch = *it->pendingPatch;
        it->pendingPatch.reset();
        store.setPatch(it.key(), patch);
        emit patchChanged(it.key(), patch);
    }
}

void Conversations::attach(Agent *adapter) {
    const auto session = active;
    adapter->setParent(this);
    runs[session].adapter = adapter;
    connect(adapter, &Agent::threadReady, this, [this, session](const QString &thread) {
        store.setThread(session, thread);
    });
    connect(adapter, &Agent::assistant, this, [this, session](const QString &id, const QString &text, bool done) {
        update(session, "message/" + id, "assistant", text, {}, done ? "completed" : "running", !done);
    });
    connect(adapter, &Agent::activity, this, [this, session](const QString &id, const QString &kind,
            const QString &label, const QString &details, const QString &state) {
        if (id.isEmpty()) {
            append(session, store.addMessage(session, kind, label, details, state));
            return;
        }
        update(session, "activity/" + id, kind, label, details, state);
    });
    connect(adapter, &Agent::diff, this, [this, session](const QString &patch) {
        runs[session].pendingPatch = patch;
        if (!patchTimer.isActive())
            patchTimer.start();
    });
    connect(adapter, &Agent::approval, this, [this, session](const QVariantMap &request) {
        runs[session].approval = request;
        emit changed(session);
    });
    connect(adapter, &Agent::finished, this, [this, session](const QString &error, bool stopped) {
        complete(session, error, stopped);
    });
    emit changed(session);
}

bool Conversations::start(Agent *adapter, const Turn &turn) {
    if (timeline.hasLater())
        timeline.latest();
    const auto prompt = store.beginTurn(active, turn.prompt);
    if (!prompt.id) {
        delete adapter;
        return false;
    }
    append(active, prompt);
    attach(adapter);
    adapter->start(turn);
    return true;
}

void Conversations::complete(qint64 session, const QString &error, bool stopped) {
    auto &run = runs[session];
    for (auto it = run.items.begin(); it != run.items.end(); ++it) {
        if (it->state == "running" || it->state == "inProgress") {
            it->state = stopped ? "interrupted" : error.isEmpty() ? "completed" : "failed";
            run.dirty.insert(it.key());
        }
    }
    flush();
    savePatches();
    auto *adapter = runs.take(session).adapter;
    adapter->disconnect(this);
    adapter->deleteLater();
    if (!error.isEmpty())
        append(session, store.addMessage(session, "error", error));
    else if (stopped)
        append(session, store.addMessage(session, "info", tr("已停止生成")));
    store.endTurn(session, error.isEmpty() && !stopped);
    emit changed(session);
    emit finished(session);
}

void Conversations::decide(bool accepted) {
    auto request = approval(active);
    if (!busy(active)) {
        // Older Relay releases stored the tutorial's unanswered prompt in SQLite.
        const auto record = store.session(active);
        if (!record.value("demo").toBool() || !record.value("examplePending").toBool())
            return;
        store.resolveExample(active);
        request = Demo::testRequest();
        attach(new Demo(record.value("agent").toString()));
    }
    if (request.isEmpty() || stopping(active) || (accepted && !request.value("canAccept", true).toBool()))
        return;
    runs[active].approval.clear();
    append(active, store.addMessage(active, "approval", accepted ? tr("已允许请求") : tr("已拒绝请求"),
           request.value("detail").toString(), accepted ? "completed" : "declined"));
    emit changed(active);
    runs[active].adapter->decide(accepted);
}

void Conversations::retranslate() {
    for (const auto &run : std::as_const(runs))
        run.adapter->retranslate();
    flush();
    timeline.retranslate();
}

void Conversations::stop() {
    if (!busy(active) || stopping(active))
        return;
    runs[active].stopping = true;
    emit changed(active);
    runs[active].adapter->interrupt();
}

void Conversations::stopAll() {
    const auto ids = runs.keys();
    for (const auto session : ids) {
        if (busy(session) && !stopping(session)) {
            runs[session].stopping = true;
            emit changed(session);
            runs[session].adapter->interrupt();
        }
    }
}
