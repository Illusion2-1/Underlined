#include "tool.h"
#include <QJsonArray>
#include <QSet>
#include <algorithm>

namespace Inference {
QJsonObject fields(const QJsonObject &properties)
{
    return {{"type", "object"}, {"properties", properties},
            {"required", QJsonArray::fromStringList(properties.keys())},
            {"additionalProperties", false}};
}

tl::expected<QList<ToolValue>, const char *> ToolSet::decode(const QList<ToolCall> &calls) const
{
    if (calls.isEmpty())
        return tl::make_unexpected("error.noTool");
    if (calls.size() > 1 && !parallel())
        return tl::make_unexpected("error.unexpectedTool");

    QSet<QString> seen;
    QList<ToolValue> values;
    for (const auto &call : calls) {
        if (!call.completed)
            return tl::make_unexpected("error.tool");
        const auto it = std::find_if(specs.cbegin(), specs.cend(), [&](const ToolSpec *spec) {
            return spec->name == call.name;
        });
        if (it == specs.cend() || seen.contains(call.name))
            return tl::make_unexpected("error.unexpectedTool");
        seen.insert(call.name);
        auto value = (*it)->decode(call.arguments);
        if (!value)
            return tl::make_unexpected(value.error());
        values.append(std::move(*value));
    }
    return values;
}
}
