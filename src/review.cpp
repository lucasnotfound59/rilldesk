#include "review.h"
#include <QFileInfo>
#include <QRegularExpression>

QVariantList Review::files(const QString &diff) {
    static const QRegularExpression hunk(R"(^@@ -(\d+)(?:,\d+)? \+(\d+)(?:,\d+)? @@)");
    QVariantList result;
    QVariantList rows;
    QString path, patch;
    int added = 0, removed = 0;
    int before = -1, after = -1;
    auto commit = [&] {
        if (!path.isEmpty()) {
            result << QVariantMap{{"path", path}, {"name", QFileInfo(path).fileName()},
                                  {"added", added}, {"removed", removed}, {"lines", rows}, {"patch", patch}};
        }
        rows.clear();
        patch.clear();
        path.clear();
        added = removed = 0;
        before = after = -1;
    };
    auto clean = [](QString name) {
        name = name.section('\t', 0, 0);
        return name.startsWith("a/") || name.startsWith("b/") ? name.mid(2) : name;
    };
    for (QString line : diff.split('\n')) {
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.startsWith("diff --git ")) {
            commit();
            const int pos = line.lastIndexOf(" b/");
            path = pos < 0 ? line.mid(11) : line.mid(pos + 3);
        }
        patch += line + '\n';
        if (before == -1 && line.startsWith("--- ") && line.mid(4) != "/dev/null")
            path = clean(line.mid(4));
        if (before == -1 && line.startsWith("+++ ") && line.mid(4) != "/dev/null")
            path = clean(line.mid(4));
        const auto match = hunk.match(line);
        if (match.hasMatch()) {
            before = match.captured(1).toInt();
            after = match.captured(2).toInt();
            rows << QVariantMap{{"sign", "@"}, {"text", line}};
        } else if (before >= 0 && !line.isEmpty() && QStringLiteral(" +-").contains(line[0])) {
            const QChar sign = line[0];
            added += sign == '+';
            removed += sign == '-';
            rows << QVariantMap{{"sign", QString(sign)}, {"text", line.mid(1)},
                                {"old", sign == '+' ? QString() : QString::number(before++)},
                                {"number", sign == '-' ? QString() : QString::number(after++)}};
        }
    }
    commit();
    return result;
}

// Use a small language-neutral token palette for unified diff previews.
QString Review::highlight(const QString &line) {
    static const QRegularExpression token(
        R"re(//.*|#[^\d].*|"[^"]*"|'[^']*'|\b(?:export|from|import|return|function|def|class|if|else|for|void|int|const|var|let|async|await|new|null|true|false)\b|\b\d+\b|\b\w+(?=\())re");
    QString output = "<pre style=\"font-family:'JetBrains Mono'; margin:0;\">";
    auto it = token.globalMatch(line);
    qsizetype from = 0;
    while (it.hasNext()) {
        const auto match = it.next();
        const auto word = match.captured();
        const QChar ch = word.front();
        QString color = "#8050b0";
        if (ch == '/' || ch == '#')
            color = "#738399";
        else if (ch == '"' || ch == '\'')
            color = "#147364";
        else if (ch.isDigit())
            color = "#ae590a";
        else if (match.capturedEnd() < line.size() && line[match.capturedEnd()] == '(')
            color = "#285cb5";
        output += line.mid(from, match.capturedStart() - from).toHtmlEscaped();
        output += "<font color=\"" + color + "\">" + word.toHtmlEscaped() + "</font>";
        from = match.capturedEnd();
    }
    return output + line.mid(from).toHtmlEscaped() + "</pre>";
}
