#pragma once

#include "core/domain/lookupresult.h"
#include <QJsonObject>
#include <variant>

namespace Inference {
struct Translation { QString text; };
struct GlossaryTranslation { QString text; };
struct Candidate { QString source; QString context; bool confirmedName; };
struct Candidates { QList<Candidate> terms; };
struct ThinkingStep { QString note; int number; int total; bool more; };
struct DraftAction {
    enum Type { View, Edit, Confirm } type;
    QString uuid;
    QString text;
};
using ToolValue = std::variant<Translation, DictionaryEntry, GlossaryTranslation, Candidates, ThinkingStep, DraftAction>;
using DecodedTool = tl::expected<ToolValue, const char *>;

enum class ToolKind { Output, Intermediate };

struct ToolSpec {
    QString name;
    QString description;
    QJsonObject parameters;
    DecodedTool (*decode)(const QJsonObject &);
    ToolKind kind = ToolKind::Output;
};

const ToolSpec &writeTranslation();
const ToolSpec &writeDictionary();
const ToolSpec &writeGlossary();
const ToolSpec &lookupGlossary();
const ToolSpec &sequentialThinking();
const ToolSpec &viewDraft();
const ToolSpec &editDraft();
const ToolSpec &confirmDraft();
inline constexpr int maxThinkingSteps = 4;
QJsonObject fields(const QJsonObject &properties);

struct ToolCall {
    QString name;
    QJsonObject arguments;
    bool completed = true;
};

// The same ordered list drives the provider's declarations and the response allowlist.
// Each tool may be called once. A combined request can return either or both results.
struct ToolSet {
    QList<const ToolSpec *> specs;
    const ToolSpec *find(const QString &name) const;
    bool parallel() const { return specs.contains(&writeTranslation()) && specs.contains(&writeDictionary()); }
    bool requiresReply() const
    {
        return specs.size() == 1 && specs.first()->kind == ToolKind::Intermediate;
    }
    tl::expected<QList<ToolValue>, const char *> decode(const QList<ToolCall> &calls) const;
};
}
