#include "jsonrpcagent.h"

JsonRpcAgent::JsonRpcAgent(const QString &name, const QString &program, QObject *parent)
    : StdioAgent(name, program, parent), versioned(name == "ACP") {
    connect(this, &Agent::finished, this, [this] {
        if (!approvals.isEmpty()) {
            approvals.clear();
            showNext();
        }
    });
}

void JsonRpcAgent::post(Object message) {
    // Codex app-server omits the JSON-RPC version. ACP requires it.
    if (versioned)
        message.insert("jsonrpc", "2.0");
    send(message);
}

void JsonRpcAgent::request(const QString &method, const Object &params) {
    pending.insert(++sequence, method);
    post({{"method", method}, {"id", sequence}, {"params", params}});
}

void JsonRpcAgent::notify(const QString &method, const Object &params) {
    post({{"method", method}, {"params", params}});
}

void JsonRpcAgent::reply(const QJsonValue &id, const Object &payload) {
    post({{"id", id}, {"result", payload}});
}

void JsonRpcAgent::receive(const Object &message) {
    const auto id = message["id"];
    const auto method = message["method"].toString();
    if (!method.isEmpty()) {
        const auto params = message["params"].toObject();
        if (id.isUndefined())
            notification(method, params);
        else
            serverRequest(method, id, params);
        return;
    }
    const auto operation = pending.take(id.toInt());
    if (operation.isEmpty())
        return;
    if (message.contains("error")) {
        finish(operation + " · " + message["error"].toObject()["message"].toString(tr("请求失败")));
    } else {
        result(operation, message["result"].toObject());
    }
}

void JsonRpcAgent::serverRequest(const QString &method, const QJsonValue &id, const Object &) {
    post({{"id", id}, {"error", Object{{"code", -32601}, {"message", "Method not found"}}}});
    emit activity({}, "info", tr("未支持的请求"), method, "declined");
}

void JsonRpcAgent::ask(const QJsonValue &id, QVariantMap card, const Object &accept,
                       const Object &decline, const Object &cancel) {
    card.insert("canAccept", !accept.isEmpty());
    if (!card.contains("scope"))
        card.insert("scope", tr("允许一次"));
    approvals.enqueue({id, card, accept, decline, cancel});
    if (approvals.size() == 1)
        showNext();
}

void JsonRpcAgent::showNext() {
    emit approval(approvals.isEmpty() ? QVariantMap{} : approvals.head().card);
}

void JsonRpcAgent::resolved(const QJsonValue &id) {
    for (int i = 0; i < approvals.size(); ++i) {
        if (approvals.at(i).id == id) {
            approvals.removeAt(i);
            if (i == 0)
                showNext();
            return;
        }
    }
}

void JsonRpcAgent::decide(bool accept) {
    if (!running() || approvals.isEmpty() || (accept && approvals.head().accept.isEmpty()))
        return;
    const auto choice = approvals.dequeue();
    reply(choice.id, accept ? choice.accept : choice.decline);
    showNext();
}

void JsonRpcAgent::cancelApprovals() {
    if (approvals.isEmpty())
        return;
    while (!approvals.isEmpty()) {
        const auto choice = approvals.dequeue();
        reply(choice.id, choice.cancel);
    }
    showNext();
}
