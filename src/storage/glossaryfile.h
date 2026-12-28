#pragma once

#include "core/domain/glossary.h"
#include <QUrl>
#include <tl/expected.hpp>

namespace GlossaryFile {
struct Contents {
    QString name;
    QString description;
    int threshold;
    QList<SharedTerm> terms;
};

tl::expected<Contents, QString> read(const QUrl &url);
QString write(const QUrl &url, const GlossaryBook &book, const QList<SharedTerm> &terms);
}
