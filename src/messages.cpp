#include "messages.h"
#include <QDateTime>

enum Role { Kind = Qt::UserRole + 1, Body, Details, State, Stamp, Heading };

QHash<int, QByteArray> Messages::roleNames() const {
    return {{Kind, "kind"}, {Body, "body"}, {Details, "details"}, {State, "statusText"},
            {Stamp, "stamp"}, {Heading, "heading"}};
}

int Messages::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : rows.size();
}

QVariant Messages::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= rows.size())
        return {};
    const auto &msg = rows.at(index.row());
    switch (role) {
    case Kind: return msg.kind;
    case Body: return msg.body;
    case Details: return msg.details;
    case State: return msg.state;
    case Stamp: return QDateTime::fromMSecsSinceEpoch(msg.time).toString("HH:mm");
    case Heading: return index.row() == 0 || rows.at(index.row() - 1).kind == "user";
    default: return {};
    }
}

QList<Message> Messages::page(qint64 before) {
    constexpr int pageSize = 80;
    auto result = store.history(selected, before, pageSize + 1);
    more = result.size() > pageSize;
    if (more)
        result.removeFirst();
    emit earlierChanged();
    return result;
}

void Messages::select(qint64 session) {
    beginResetModel();
    selected = session;
    rows = page(0);
    endResetModel();
    emit tailChanged();
}

void Messages::retranslate() {
    if (rows.isEmpty())
        return;
    const auto refreshed = store.history(selected, rows.last().id + 1, rows.size());
    for (int i = 0; i < refreshed.size() && i < rows.size(); ++i) {
        if (rows[i].id == refreshed[i].id && rows[i].body != refreshed[i].body) {
            rows[i].body = refreshed[i].body;
            emit dataChanged(index(i), index(i), {Body});
        }
    }
}

int Messages::earlier() {
    if (!more || rows.isEmpty())
        return 0;
    const auto items = page(rows.first().id);
    if (items.isEmpty())
        return 0;
    beginInsertRows({}, 0, items.size() - 1);
    rows = items + rows;
    endInsertRows();
    emit dataChanged(index(items.size()), index(items.size()), {Heading});
    return items.size();
}

void Messages::append(const Message &msg) {
    beginInsertRows({}, rows.size(), rows.size());
    rows.append(msg);
    endInsertRows();
    emit tailChanged();
}

void Messages::change(const Message &msg) {
    for (int i = rows.size() - 1; i >= 0; --i) {
        if (rows[i].id == msg.id) {
            rows[i] = msg;
            emit dataChanged(index(i), index(i), {Body, Details, State});
            emit tailChanged();
            break;
        }
    }
}
