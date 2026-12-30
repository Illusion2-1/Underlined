#include "drafthistory.h"
#include <QJsonArray>
#include <QUuid>
#include <algorithm>

namespace Inference {
namespace {
struct EditError { const char *reason; qsizetype number = 0; };

tl::expected<QString, EditError> revise(const QString &parent, const QList<DraftEdit> &edits)
{
    // Resolve every span against the immutable parent, even when replacements change length.
    struct Match { qsizetype start; qsizetype index; };
    QList<Match> matches;
    for (qsizetype i = 0; i < edits.size(); ++i) {
        const auto &edit = edits[i];
        auto at = parent.indexOf(edit.before);
        for (int n = 1; at >= 0 && n < edit.occurrence; ++n)
            at = parent.indexOf(edit.before, at + 1);
        if (at < 0)
            return tl::make_unexpected(EditError{"match_not_found", i + 1});
        if (!edit.occurrence && parent.indexOf(edit.before, at + 1) >= 0)
            return tl::make_unexpected(EditError{"ambiguous_match", i + 1});
        matches.append({at, i});
    }
    // For identical starts, flag the later edit in the model's call order.
    std::stable_sort(matches.begin(), matches.end(), [](const Match &a, const Match &b) {
        return a.start < b.start;
    });
    QString text;
    qsizetype cursor = 0;
    for (const auto &match : matches) {
        if (match.start < cursor)
            return tl::make_unexpected(EditError{"overlapping_edits", match.index + 1});
        const auto &edit = edits[match.index];
        text += QStringView(parent).sliced(cursor, match.start - cursor);
        text += edit.after;
        cursor = match.start + edit.before.size();
    }
    text += QStringView(parent).sliced(cursor);
    if (text.trimmed().isEmpty())
        return tl::make_unexpected(EditError{"empty_translation"});
    if (text == parent)
        return tl::make_unexpected(EditError{"no_change"});
    return text;
}
}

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
        QString text;
        if (write) {
            text = write->text;
        } else {
            const auto revised = revise(existing->text, action->edits);
            if (!revised) {
                result.insert("error", revised.error().reason);
                if (revised.error().number)
                    result.insert("edit_number", revised.error().number);
                return ToolReply{result, revised.error().reason};
            }
            text = *revised;
        }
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
