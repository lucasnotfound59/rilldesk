#pragma once

#include "agent.h"
#include <QJsonObject>
#include <QProcess>
#include <QQueue>
#include <QTimer>

class Codex final : public Agent {
    Q_OBJECT
public:
    explicit Codex(QString executable, QObject *parent = nullptr);
    ~Codex() override;
    void start(const Turn &turn) override;
    void interrupt() override;
    void decide(bool accept) override;

private:
    void send(const QJsonObject &object);
    void request(const QString &method, const QJsonObject &params);
    void readLines();
    void dispatch(const QJsonObject &object);
    void result(const QString &method, const QJsonObject &payload);
    void notification(const QString &method, const QJsonObject &params);
    void serverRequest(const QString &method, const QJsonValue &id, const QJsonObject &params);
    void nextApproval();
    void finish(const QString &error = {});

    QProcess process;
    QTimer timeout;
    QString executable;
    QByteArray buffer;
    QByteArray diagnostics;
    Turn turn;
    QString turnId;
    QHash<int, QString> pending;
    QHash<QString, QString> changePaths;
    QQueue<QPair<QJsonValue, QVariantMap>> approvals;
    int sequence = 0;
    bool ended = false;
    bool stopping = false;
};
