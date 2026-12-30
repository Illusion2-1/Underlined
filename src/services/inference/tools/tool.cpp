#include "tool.h"
#include <QJsonArray>
#include <QSet>

namespace Inference {
QJsonObject fields(const QJsonObject &properties)
{
    return {{"type", "object"}, {"properties", properties},
            {"required", QJsonArray::fromStringList(properties.keys())},
            {"additionalProperties", false}};
}

const ToolSpec *ToolSet::find(const QString &name) const
{
    for (const auto *spec : specs)
        if (spec->name == name)
            return spec;
    return nullptr;
}

tl::expected<QList<ToolValue>, const char *> ToolSet::decode(const QList<ToolCall> &calls) const
{
    if (calls.isEmpty())
        return tl::make_unexpected("error.noTool");
    if (calls.size() > 1 && !parallel)
        return tl::make_unexpected("error.unexpectedTool");

    QSet<QString> seen;
    QList<ToolValue> values;
    for (const auto &call : calls) {
        if (!call.completed)
            return tl::make_unexpected("error.tool");
        const auto *spec = find(call.name);
        if (!spec || (seen.contains(call.name) && spec != &editDraft()))
            return tl::make_unexpected("error.unexpectedTool");
        seen.insert(call.name);
        auto value = spec->decode(call.arguments);
        if (!value)
            return tl::make_unexpected(value.error());
        values.append(std::move(*value));
    }
    return values;
}
}
