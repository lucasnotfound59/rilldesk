#pragma once
#include <QVariantList>

namespace Review {
QVariantList files(const QString &diff);
QString highlight(const QString &line);
}
