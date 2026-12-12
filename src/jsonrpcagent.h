#pragma once

#include "stdioagent.h"

#include <QQueue>

// Codex and ACP both multiplex responses, notifications and server requests on one stream.
class JsonRpcAgent : public StdioAgent {
    Q_OBJECT
public:
    void decide(bool accept) final;

protected:
    JsonRpcAgent(const QString &name, const QString &program, QObject *parent);
    void request(const QString &method, const Object &params);
    void notify(const QString &method, const Object &params);
    void reply(const QJsonValue &id, const Object &payload);
    void ask(const QJsonValue &id, QVariantMap card, const Object &accept,
             const Object &decline, const Object &cancel);
    void resolved(const QJsonValue &id);
    void cancelApprovals();

    virtual void serverRequest(const QString &method, const QJsonValue &id, const Object &params);

private:
    virtual void result(const QString &method, const Object &payload) = 0;
    virtual void notification(const QString &method, const Object &params) = 0;
    void receive(const Object &message) final;
    void post(Object message);
    void showNext();

    struct Approval {
        QJsonValue id;
        QVariantMap card;
        Object accept, decline, cancel;
    };
    QQueue<Approval> approvals;
    QHash<int, QString> pending;
    int sequence = 0;
    bool versioned;
};
