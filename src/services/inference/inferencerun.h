#pragma once

#include "discovery.h"
#include "drafthistory.h"
#include "input.h"

namespace Inference {
enum class Stage { Discovery, Thinking, Writing, Review, Dictionary, Resolution };
enum class PreviewMode { None, TranslationOnly, WithTextFallback };

struct InferencePlan {
    Stage stage = Stage::Writing;
    ToolSet tools;
    QString instructions;
    QString content;
    PreviewMode preview = PreviewMode::None;
    QString reviewDraft; // Latest saved version stays visible while another tool is running.
    QByteArray jpeg;
    QString prefix; // Only complete, acknowledged non-final segments.
    int outputLimit = 0;

    bool isPreparation() const { return stage == Stage::Discovery || stage == Stage::Thinking; }
};

// A run spans one lookup. The transport owns the wire history and accounts for each turn.
class InferenceRun
{
public:
    explicit InferenceRun(const InferenceInput &input);
    const InferencePlan &plan() const { return current; }
    bool shortenTurn();
    Outcome advance(const QList<ToolCall> &calls);
    Failure invalid(const char *messageId) const;

private:
    void prepareTranslation(bool hasMatches);
    Outcome discover(const Candidates &candidates);
    Outcome think(const ThinkingStep &step);
    Outcome review(const ToolValue &value);
    Outcome parallelEdits(const QList<ToolValue> &values);
    Outcome finish(QList<ToolValue> values);

    TranslationConstraints constraints;
    QString sourceInstruction;
    InferencePlan current;
    InferencePlan writing;
    GlossaryDiscovery discovery;
    DraftHistory drafts;
    QList<TermObservation> observations;
    bool sequential;
    bool loop;
    bool corrected = false;
    int steps = 0;
    int segments = 0;
    int lengthRetries = 0;
};
}
