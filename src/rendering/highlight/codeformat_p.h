#pragma once
#include <QString>

namespace CodeFormat {
// Escaped text and inline colour tags, without a surrounding block.
QString html(const QString &code, const QString &languageOrPath);
}
