#pragma once

#include "core/domain/lookupresult.h"
#include <QJsonObject>
#include <variant>

namespace Inference {
struct Translation { QString text; };
struct GlossaryTranslation { QString text; };
struct Candidates { QList<TermObservation> terms; };
using ToolValue = std::variant<Translation, DictionaryEntry, GlossaryTranslation, Candidates>;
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
    bool requiresReply() const
    {
        return specs.size() == 1 && specs.first()->kind == ToolKind::Intermediate;
    }
    tl::expected<QList<ToolValue>, const char *> decode(const QList<ToolCall> &calls) const;
};
}
