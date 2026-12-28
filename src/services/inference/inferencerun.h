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
    QString reviewDraft; // Latest saved version stays visible while another tool is running.
    QString toolOutput;
    QByteArray jpeg;
};

// Corrections retry the same input. Interactive tools instead append one call and reply.
struct Continue {
    bool appendReply = false;
    const char *reason = nullptr; // Static code for a validation or correction, never tool output.
};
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
    QString wordingRules(bool withGlossary) const;
    void discover(const InferenceInput &input);
    Outcome apply(const Candidates &candidates);
    void prepareTranslation();
    Outcome think(const ThinkingStep &step);
    Outcome review(const ToolValue &value);
    Continue reply(const QJsonObject &result, const char *reason = nullptr);
    bool foreignScript(const QString &text) const;
    enum class Issue { None, Source, Missing };
    Issue check(const QString &translation) const;
    struct Draft { QString text; QString parent; Issue issue; };

    TranslationPolicy policy;
    QString language;
    InferencePlan current;
    InferencePlan writing;
    QList<TermMatch> matches;
    QMap<QString, int> required;
    QMap<QString, int> allowed;
    QList<TermObservation> observations;
    QString unmatched;
    bool corrected = false;
    int steps = 0;
    int reviewTurns = 0;
    QMap<QString, Draft> drafts;
};
}
