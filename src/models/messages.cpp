#include "messages.h"
#include <QDateTime>

enum Role { Kind = Qt::UserRole + 1, Body, Details, State, Stamp, Matched, MatchOffset };

QHash<int, QByteArray> Messages::roleNames() const {
    return {{Kind, "kind"}, {Body, "body"}, {Details, "details"}, {State, "statusText"},
            {Stamp, "stamp"}, {Matched, "matched"}, {MatchOffset, "matchOffset"}};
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
    case Matched: return index.row() == match;
    case MatchOffset: return index.row() == match ? offset : 0;
    default: return {};
    }
}

QList<Message> Messages::page(qint64 edge, bool forward) {
    constexpr int pageSize = 80;
    auto result = store.history(selected, edge, pageSize + 1, forward);
    const bool more = result.size() > pageSize;
    if (forward)
        after = more;
    else
        before = more;
    if (more)
        result.removeAt(forward ? result.size() - 1 : 0);
    return result;
}

void Messages::select(qint64 session, qint64 message, int position) {
    beginResetModel();
    selected = session;
    offset = position;
    match = -1;
    after = false;
    rows = page(message ? message + 1 : 0, false);
    if (message && !rows.isEmpty() && rows.last().id == message) {
        match = rows.size() - 1;
        rows.append(page(message, true));
    } else if (message) {
        rows = page(0, false);
    }
    endResetModel();
    emit windowChanged();
    if (match < 0)
        emit tailChanged();
}

void Messages::retranslate() {
    auto stored = rows.size();
    while (stored && rows.at(stored - 1).id < 0)
        --stored;
    if (!stored)
        return;
    const auto refreshed = store.history(selected, rows.at(stored - 1).id + 1, stored);
    for (int i = 0; i < refreshed.size() && i < rows.size(); ++i) {
        if (rows[i].id == refreshed[i].id && rows[i].body != refreshed[i].body) {
            rows[i].body = refreshed[i].body;
            emit dataChanged(index(i), index(i), {Body});
        }
    }
    emit windowChanged();
}

int Messages::earlier() {
    if (!before || rows.isEmpty())
        return 0;
    const auto items = page(rows.first().id, false);
    if (!items.isEmpty()) {
        beginInsertRows({}, 0, items.size() - 1);
        rows = items + rows;
        if (match >= 0)
            match += items.size();
        endInsertRows();
    }
    emit windowChanged();
    return items.size();
}

void Messages::later() {
    if (!after || rows.isEmpty())
        return;
    const auto items = page(rows.last().id, true);
    if (!items.isEmpty()) {
        beginInsertRows({}, rows.size(), rows.size() + items.size() - 1);
        rows.append(items);
        endInsertRows();
    }
    emit windowChanged();
}

void Messages::append(const Message &msg) {
    if (after)
        return;
    beginInsertRows({}, rows.size(), rows.size());
    rows.append(msg);
    endInsertRows();
    emit tailChanged();
}

void Messages::assigned(qint64 temporary, qint64 durable) {
    for (auto it = rows.rbegin(); it != rows.rend(); ++it) {
        if (it->id == temporary) {
            it->id = durable;
            return;
        }
    }
}

bool Messages::change(const Message &msg) {
    for (int i = rows.size() - 1; i >= 0; --i) {
        const auto &old = rows.at(i);
        if (old.id == msg.id) {
            if (old.body == msg.body && old.details == msg.details && old.state == msg.state)
                return true;
            rows[i] = msg;
            emit dataChanged(index(i), index(i), {Body, Details, State});
            emit tailChanged();
            return true;
        }
    }
    return false;
}
