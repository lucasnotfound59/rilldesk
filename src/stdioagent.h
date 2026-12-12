#pragma once

#include "agent.h"
#include <QJsonObject>
#include <QProcess>
#include <QTimer>

// Owns the subprocess, JSONL framing and one turn's startup, cancellation and shutdown.
class StdioAgent : public Agent {
    Q_OBJECT
public:
    ~StdioAgent() override;
    void interrupt() final;

protected:
    using Object = QJsonObject;
    StdioAgent(QString name, QString executable, QObject *parent);
    void launch(const Turn &input, const QStringList &arguments);
    void send(const Object &message);
    void ready();
    void finish(const QString &error = {}, bool interrupted = false);
    bool running() const { return state == Running; }
    bool stopping() const { return state == Stopping; }

    Turn turn;

private:
    virtual void connected() = 0;
    virtual void receive(const Object &message) = 0;
    virtual void cancel() = 0;
    void readLines(bool last = false);
    void exited(int code);

    enum State { Idle, Starting, Running, Stopping, Closing, Ended };
    State state = Idle;
    QString name;
    QString executable;
    QProcess process;
    QTimer timeout;
    QByteArray buffer;
    QString finalError;
    bool interrupted = false;
};
