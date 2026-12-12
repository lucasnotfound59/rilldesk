#pragma once
#include "agent.h"
#include <QTimer>

class Demo final : public Agent {
    Q_OBJECT
public:
    explicit Demo(QString agent, QObject *parent = nullptr);
    void start(const Turn &turn) override;
    void interrupt() override;
    void decide(bool accept) override;
    static QVariantMap testRequest();

private:
    void stream(const QString &text);
    QTimer timer;
    QString name;
    QString answer;
    int offset = 0;
};
