#pragma once

#include "outcome.h"
#include "tools/tool.h"
#include "translationconstraints.h"
#include <QMap>

namespace Inference {
// One review loop per lookup. Saved versions never change, including after edits.
class DraftHistory
{
public:
    static constexpr int maxTurns = 12;
    Outcome apply(const ToolValue &value, const TranslationConstraints &constraints);
    const QString &latest() const { return lastSaved; }

private:
    using Issue = TranslationConstraints::Issue;
    struct Draft { QString text; QString parent; Issue issue; };
    QMap<QString, Draft> drafts;
    QString lastSaved;
    int turns = 0;
};
}
