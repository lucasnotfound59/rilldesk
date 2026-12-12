#pragma once

#include "store.h"
#include <QAbstractListModel>

class Messages : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(bool hasEarlier READ hasEarlier NOTIFY earlierChanged)
public:
    explicit Messages(Store &store) : store(store) {}
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    bool hasEarlier() const { return more; }
    void select(qint64 session);
    void retranslate();
    void append(const Message &msg);
    void change(const Message &msg);
    Q_INVOKABLE int earlier();

signals:
    void earlierChanged();
    void tailChanged();

private:
    QList<Message> page(qint64 before);
    Store &store;
    QList<Message> rows;
    qint64 selected = 0;
    bool more = false;
};
