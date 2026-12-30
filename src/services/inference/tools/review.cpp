#include "tool.h"
#include <QJsonArray>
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
    if (QUuid(uuid).isNull() || args.size() != (type == DraftAction::Edit ? 2 : 1))
        return tl::make_unexpected("error.draftArgs");
    DraftAction draft{type, uuid, {}};
    if constexpr (type == DraftAction::Edit) {
        const auto edits = args["edits"].toArray();
        if (edits.isEmpty() || edits.size() > maxDraftEdits)
            return tl::make_unexpected("error.draftArgs");
        for (const QJsonValue edit : edits) {
            const auto before = edit["old"].toString();
            const auto occurrence = edit["occurrence"].toInt(-1);
            if (edit.toObject().size() != 3 || before.isEmpty() || !edit["new"].isString() || occurrence < 0)
                return tl::make_unexpected("error.draftArgs");
            draft.edits.append({before, edit["new"].toString(), occurrence});
        }
    }
    return ToolValue{std::move(draft)};
}
}

const ToolSpec &sequentialThinking()
{
    static const QJsonObject index{{"type", "integer"}, {"minimum", 1}, {"maximum", maxThinkingSteps}};
    static const ToolSpec spec{"sequential_thinking",
        "Record one concise translation checkpoint for this request, such as an entity identity or a wording decision.",
        fields({{"thought", QJsonObject{{"type", "string"}, {"maxLength", 480}}},
                {"thoughtNumber", index}, {"totalThoughts", index},
                {"nextThoughtNeeded", QJsonObject{{"type", "boolean"}}}}), step};
    return spec;
}

const ToolSpec &viewDraft()
{
    static const ToolSpec spec{"view-uuid", "Inspect an existing translation draft and its validation result.",
        fields({{"uuid", uuidField}}), action<DraftAction::View>};
    return spec;
}

const ToolSpec &editDraft()
{
    static const auto edit = fields({
        {"old", QJsonObject{{"type", "string"}, {"minLength", 1},
            {"description", "Short exact text from the parent draft."}}},
        {"new", QJsonObject{{"type", "string"},
            {"description", "Replacement; empty to delete. To insert, retain a short anchor."}}},
        {"occurrence", QJsonObject{{"type", "integer"}, {"minimum", 0},
            {"description", "0 requires a unique match. Otherwise count matches from 1, including overlaps."}}}
    });
    static const QJsonObject edits{{"type", "array"}, {"items", edit}, {"minItems", 1}, {"maxItems", maxDraftEdits}};
    static const ToolSpec spec{"edit-uuid",
        "Create a child draft with non-overlapping replacements. All match the same parent; all succeed or none apply.",
        fields({{"uuid", uuidField}, {"edits", edits}}), action<DraftAction::Edit>};
    return spec;
}

const ToolSpec &confirmDraft()
{
    static const ToolSpec spec{"confirm-uuid", "Finish by choosing the UUID of a reviewed, valid translation.",
        fields({{"uuid", uuidField}}), action<DraftAction::Confirm>};
    return spec;
}
}
