#pragma once
#include "agent.h"
#include "messages.h"
#include <QSettings>
#include <QTimer>
#include <QUrl>

class Workbench : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList projects READ projects NOTIFY projectsChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(QVariantList changes READ changes NOTIFY changesChanged)
    Q_PROPERTY(Messages *messages READ messages CONSTANT)
    Q_PROPERTY(QString executable READ executable WRITE setExecutable NOTIFY executableChanged)
public:
    explicit Workbench(const QString &database, QObject *parent = nullptr);
    ~Workbench() override;
    QVariantList projects() const;
    QVariantMap current() const;
    QVariantList changes() const { return files; }
    Messages *messages() { return &timeline; }
    QString executable() const;
    void setExecutable(const QString &program);

    Q_INVOKABLE void select(qint64 session);
    Q_INVOKABLE void newSession(qint64 project, const QString &agent);
    Q_INVOKABLE void openProject(const QUrl &folder);
    Q_INVOKABLE void rename(const QString &title);
    Q_INVOKABLE void saveDraft(const QString &text);
    Q_INVOKABLE void configure(const QString &model, bool writable);
    Q_INVOKABLE bool send(const QString &text);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void decide(bool accepted);
    Q_INVOKABLE void copy(const QString &text);
    Q_INVOKABLE QString highlight(const QString &line) const;
    Q_INVOKABLE QString markdown(const QString &text) const;

signals:
    void currentChanged();
    void projectsChanged();
    void changesChanged();
    void selected();
    void executableChanged();
    void notice(const QString &text);

private:
    struct Run {
        Agent *adapter = nullptr;
        QVariantMap approval;
        QHash<QString, Message> items;
        QSet<QString> dirty;
        bool stopping = false;
    };
    Agent *begin(qint64 session, bool demo, const QString &agent);
    Message append(qint64 session, const QString &kind, const QString &body,
                   const QString &detail = {}, const QString &state = {});
    void flush();
    void complete(qint64 session, const QString &error, bool stopped);
    void refresh(qint64 session);
    QSettings settings;
    Store store;
    Messages timeline;
    QHash<qint64, Run> runs;
    void persistDraft();
    QString draft;
    QTimer draftTimer;
    QTimer updateTimer;
    QTimer dateTimer;
    qint64 active = 0;
    QVariantList files;
    QString demoExecutable;
    const bool ephemeral;
};
