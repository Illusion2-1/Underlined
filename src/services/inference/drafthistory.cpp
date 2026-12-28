#include "drafthistory.h"
#include <QJsonArray>
#include <QUuid>

namespace Inference {
Outcome DraftHistory::apply(const ToolValue &value, const TranslationConstraints &constraints)
{
    const auto *action = std::get_if<DraftAction>(&value);
    const auto *write = std::get_if<Translation>(&value);
    if (!write && !action)
        return Failure{"error.unexpectedTool", "invalid_tool_call"};

    QString uuid = action ? action->uuid : QString{};
    const auto existing = drafts.constFind(uuid);
    // A valid confirmation is still allowed on the last turn.
    if (action && action->type == DraftAction::Confirm && existing != drafts.cend()
        && existing->issue == Issue::None)
        return LookupOutput{existing->text, {}, {}};
    if (++turns >= maxTurns)
        return Failure{"error.reviewLimit", "review_limit", true};

    QJsonObject result{{"remaining_calls", maxTurns - turns}};
    if (action && existing == drafts.cend()) {
        result.insert("error", "unknown_uuid");
        result.insert("available", QJsonArray::fromStringList(drafts.keys()));
        return ToolReply{result, "unknown_uuid"};
    }
    if (write || (action && action->type == DraftAction::Edit)) {
        const auto &text = write ? write->text : action->text;
        const auto parent = uuid;
        uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
        drafts.insert(uuid, {text, parent, constraints.check(text)});
        lastSaved = text;
    }
    const auto &draft = drafts.constFind(uuid).value();
    result.insert("uuid", uuid);
    if (!draft.parent.isEmpty())
        result.insert("parent_uuid", draft.parent);
    if (action && action->type == DraftAction::View)
        result.insert("translation", draft.text);
    const auto *issue = draft.issue == Issue::Missing ? "missing_required_renderings"
                      : draft.issue == Issue::Source ? "untranslated_source" : nullptr;
    result.insert("validation", issue ? issue : "ok");
    if (action && action->type == DraftAction::Confirm)
        result.insert("error", "rejected: revise this draft or choose another valid one");
    return ToolReply{result, issue};
}
}
