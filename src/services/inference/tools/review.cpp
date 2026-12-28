#include "tool.h"
#include <QUuid>

namespace Inference {
namespace {
DecodedTool step(const QJsonObject &args)
{
    const auto note = args["thought"].toString().simplified();
    const auto number = args["thoughtNumber"].toInt();
    const auto total = args["totalThoughts"].toInt();
    if (args.size() != 4 || note.isEmpty() || note.size() > 480 || number < 1
        || total < number || total > maxThinkingSteps || !args["nextThoughtNeeded"].isBool())
        return tl::make_unexpected("error.thinkingArgs");
    return ToolValue{ThinkingStep{note, number, total, args["nextThoughtNeeded"].toBool()}};
}

const QJsonObject uuidField{{"type", "string"}, {"description", "Exact UUID returned for a draft in this request."}};

template<DraftAction::Type type>
DecodedTool action(const QJsonObject &args)
{
    const auto uuid = args["uuid"].toString();
    const auto text = args["translation"].toString();
    if (QUuid(uuid).isNull()
        || (type == DraftAction::Edit ? args.size() != 2 || text.trimmed().isEmpty() : args.size() != 1))
        return tl::make_unexpected("error.draftArgs");
    return ToolValue{DraftAction{type, uuid, text}};
}
}

const ToolSpec &sequentialThinking()
{
    static const QJsonObject index{{"type", "integer"}, {"minimum", 1}, {"maximum", maxThinkingSteps}};
    static const ToolSpec spec{"sequential_thinking",
        "Record one concise translation checkpoint for this request, such as an entity identity or a wording decision.",
        fields({{"thought", QJsonObject{{"type", "string"}, {"maxLength", 480}}},
                {"thoughtNumber", index}, {"totalThoughts", index},
                {"nextThoughtNeeded", QJsonObject{{"type", "boolean"}}}}), step, ToolKind::Intermediate};
    return spec;
}

const ToolSpec &viewDraft()
{
    static const ToolSpec spec{"view-uuid", "Inspect an existing translation draft and its validation result.",
        fields({{"uuid", uuidField}}), action<DraftAction::View>, ToolKind::Intermediate};
    return spec;
}

const ToolSpec &editDraft()
{
    static const ToolSpec spec{"edit-uuid", "Branch from this UUID. Supply the complete revised translation.",
        fields({{"uuid", uuidField}, {"translation", QJsonObject{{"type", "string"}}}}),
        action<DraftAction::Edit>, ToolKind::Intermediate};
    return spec;
}

const ToolSpec &confirmDraft()
{
    static const ToolSpec spec{"confirm-uuid", "Finish by choosing the UUID of a reviewed, valid translation.",
        fields({{"uuid", uuidField}}), action<DraftAction::Confirm>};
    return spec;
}
}
