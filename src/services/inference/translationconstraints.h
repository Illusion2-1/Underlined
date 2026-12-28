#pragma once

#include <QMap>
#include <QString>

namespace Inference {
// Counts are per selection. Each check starts from the full, unchanged budget.
struct TranslationConstraints {
    enum class Issue { None, Source, Missing };
    QString language;
    QString sourceTolerance;
    QMap<QString, int> required;
    QMap<QString, int> allowed;

    bool foreignScript(const QString &text) const;
    Issue check(const QString &translation) const;
};
}
