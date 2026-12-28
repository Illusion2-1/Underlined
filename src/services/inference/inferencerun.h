#pragma once

#include "input.h"
#include "tools/tool.h"
#include <QMap>

namespace Inference {
enum class PreviewMode { None, TranslationOnly, WithTextFallback };

struct InferencePlan {
    ToolSet tools;
    QString instructions;
    QString content;
    PreviewMode preview = PreviewMode::None;
    QString toolOutput;
    QByteArray jpeg;
};

struct Continue {};
struct Failure {
    const char *messageId;
    const char *reason;
    bool retryable = false;
};
using Outcome = std::variant<Continue, LookupOutput, Failure>;

// A run spans one lookup. The transport owns the wire history and accounts for each turn.
class InferenceRun
{
public:
    explicit InferenceRun(const InferenceInput &input);
    const InferencePlan &plan() const { return current; }
    Outcome advance(const QList<ToolCall> &calls);
    Failure invalid(const char *messageId) const;

private:
    void discover(const InferenceInput &input);
    bool apply(const Candidates &candidates);
    bool accepts(const QString &translation) const;

    InferencePlan current;
    InferencePlan afterDiscovery;
    QList<TermMatch> matches;
    QMap<QString, int> required;
    QList<TermObservation> observations;
    QString unmatched;
    bool corrected = false;
};
}
