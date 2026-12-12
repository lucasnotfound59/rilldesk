#pragma once
#include <QVariantList>

namespace Review {
// Each change keeps the original patch, display rows, line counts and paths.
// Status is one of modified, added, deleted, renamed, copied. A binary or
// mode-only change is valid even when it has no display rows.
QVariantList files(const QString &diff);
// The file path is optional. Unknown languages use language-neutral highlighting.
QString highlight(const QString &line, const QString &path = {});
}
