#pragma once

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>

struct Message {
    qint64 id = 0;
    QString kind;
    QString body;
    QString details;
    QString state;
    qint64 time = 0;
};

class Store {
public:
    explicit Store(const QString &path);
    ~Store();
    Q_DISABLE_COPY_MOVE(Store)

    QSqlQuery query(const QString &sql, const QVariantList &values = {}) const;
    qint64 addProject(const QString &name, const QString &path, bool demo);
    qint64 addSession(qint64 project, const QString &title, const QString &agent, qint64 time);
    Message addMessage(qint64 session, const QString &kind, const QString &body,
                       const QString &details = {}, const QString &state = {}, qint64 time = 0);
    void updateMessage(const Message &msg);
    QList<Message> history(qint64 session, qint64 before, int count) const;
    static QString demoPatch();

private:
    void examples();
    QSqlDatabase db;
};
