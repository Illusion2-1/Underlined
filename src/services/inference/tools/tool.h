#pragma once

#include "core/domain/lookupresult.h"
#include <QJsonObject>
#include <variant>

namespace Inference {
struct Translation { QString text; };
struct TranslationPart { QString text; };
struct GlossaryTranslation { QString text; TermUsage usage; };
struct Candidate { QString source; QString context; bool confirmedName; };
struct OtherSense { QString term; QString quote; int sense = 0; };
struct Candidates {
    QList<Candidate> terms;
    QList<OtherSense> otherSenses;
};
struct ThinkingStep { QString note; int number; int total; bool more; };
struct HistorySearch { QString query; bool remote; };
struct DraftEdit { QString before; QString after; int occurrence; };
struct DraftAction {
    enum Type { View, Edit, Confirm } type;
    QString uuid;
    QList<DraftEdit> edits;
};
using ToolValue = std::variant<Translation, TranslationPart, DictionaryEntry, GlossaryTranslation, Candidates, ThinkingStep,
                               DraftAction, HistorySearch>;
using DecodedTool = tl::expected<ToolValue, const char *>;

struct ToolSpec {
    QString name;
    QString description;
    QJsonObject parameters;
    DecodedTool (*decode)(const QJsonObject &);
};

const ToolSpec &writeTranslation();
const ToolSpec &appendTranslation();
const ToolSpec &writeDictionary();
const ToolSpec &writeGlossary();
const ToolSpec &lookupGlossary();
const ToolSpec &sequentialThinking();
const ToolSpec &localHistory();
const ToolSpec &semanticHistory();
const ToolSpec &viewDraft();
const ToolSpec &editDraft();
const ToolSpec &confirmDraft();
inline constexpr int maxThinkingSteps = 4;
inline constexpr int maxDraftEdits = 32;
QJsonObject fields(const QJsonObject &properties);

struct ToolCall {
    QString name;
    QJsonObject arguments;
    bool completed = true;
};

// The same ordered list drives the provider's declarations and the response allowlist.
// Only edit-uuid may repeat. The review stage merges those calls into one revision.
struct ToolSet {
    QList<const ToolSpec *> specs;
    bool parallel = false;

    const ToolSpec *find(const QString &name) const;
    tl::expected<QList<ToolValue>, const char *> decode(const QList<ToolCall> &calls) const;
};
}
