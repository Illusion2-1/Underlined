#pragma once

#include "translationconstraints.h"
#include "tools/tool.h"
#include <optional>

namespace Inference {
struct DiscoveryResult {
    TranslationConstraints constraints;
    QList<TermObservation> observations;
    QJsonObject reply;
    bool hasMatches = false;
};

// Only the discovery turn needs the unclaimed source spans.
struct GlossaryDiscovery {
    QString source;
    QList<TermMatch> known;
    QString strategy;
    QString rules;

    std::optional<DiscoveryResult> collect(const Candidates &candidates, TranslationConstraints constraints) const;
};
}
