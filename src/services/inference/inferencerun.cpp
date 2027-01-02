#include "inferencerun.h"
#include "prompts.h"
#include "core/log.h"
#include <algorithm>
#include <utility>

namespace Inference {
InferenceRun::InferenceRun(const InferenceInput &input)
    : constraints{input.language, input.policy.sourceTolerance}, sourceInstruction(Prompts::source(input.sourceLanguage)),
      sequential(input.policy.sequentialThinking), loop(input.policy.loopConfirm)
{
    const bool combined = input.task == InferenceTask::Both && !loop;
    current.content = Prompts::content(input);
    current.instructions = Prompts::instructions(input, combined);
    current.jpeg = input.jpeg;
    current.outputLimit = input.limits.output;
    if (input.task == InferenceTask::Dictionary) {
        current.stage = Stage::Dictionary;
        current.tools.specs = {&writeDictionary()};
        return;
    }
    if (input.task == InferenceTask::Glossary) {
        current.stage = Stage::Resolution;
        current.tools.specs = {&writeGlossary()};
        return;
    }

    current.tools.specs = {&writeTranslation()};
    if (combined) {
        current.tools.specs.append(&writeDictionary());
        current.tools.parallel = true;
    }
    current.tools.specs.append(&appendTranslation());
    if (input.canSearchHistory())
        current.tools.specs.append(input.vectorApi.ready() ? &semanticHistory() : &localHistory());
    if (loop)
        current.preview = PreviewMode::TranslationOnly;
    else if (constraints.sourceTolerance != "strict")
        current.preview = input.glossary.enabled || sequential
            ? PreviewMode::TranslationOnly : PreviewMode::WithTextFallback;

    if (!input.glossary.enabled && !sequential)
        return;
    writing = current;
    if (input.glossary.enabled) {
        discovery = {input.input, input.glossary.matches, input.policy.strategy, input.glossary.rules};
        current.stage = Stage::Discovery;
        current.tools = {{&lookupGlossary()}};
        current.preview = PreviewMode::None;
        current.jpeg.clear();
        current.instructions = Prompts::discovery(discovery.strategy) + sourceInstruction;
    } else {
        prepareTranslation(false);
    }
}

void InferenceRun::prepareTranslation(bool hasMatches)
{
    const auto rules = discovery.rules.isEmpty() ? QString{} : Prompts::translationRules();
    writing.instructions += rules;
    if (!sequential) {
        current = std::move(writing);
        return;
    }
    current.jpeg = writing.jpeg;
    current.stage = Stage::Thinking;
    current.tools = {{&sequentialThinking()}};
    current.preview = PreviewMode::None;
    current.instructions = Prompts::thinking(constraints, hasMatches) + sourceInstruction + rules;
}

Outcome InferenceRun::discover(const Candidates &candidates)
{
    auto result = discovery.collect(candidates, constraints);
    if (!result)
        return invalid("error.glossaryArgs");
    constraints = std::move(result->constraints);
    observations = std::move(result->observations);
    prepareTranslation(result->hasMatches);
    discovery = {};
    return ToolReply{result->reply};
}

Outcome InferenceRun::think(const ThinkingStep &step)
{
    if (step.number != steps + 1)
        return invalid("error.thinkingArgs");
    ++steps;
    const bool more = step.more && steps < maxThinkingSteps;
    if (!more)
        current = std::move(writing);
    return ToolReply{{{"thoughtNumber", steps}, {"totalThoughts", step.total}, {"thought", step.note},
                      {"nextThoughtNeeded", more}, {"next", more ? "sequential_thinking" : "write_translation"}}};
}

Outcome InferenceRun::review(const ToolValue &value)
{
    auto outcome = drafts.apply(value, constraints);
    if (auto *result = std::get_if<LookupOutput>(&outcome)) {
        result->observations = std::move(observations);
    } else if (std::holds_alternative<ToolReply>(outcome)) {
        if (current.stage == Stage::Writing) {
            // Only stream the initial write. Show later edits once the whole batch succeeds.
            current.stage = Stage::Review;
            current.preview = PreviewMode::None;
            current.tools = {{&viewDraft(), &editDraft(), &confirmDraft(), &writeTranslation()}, true};
            current.instructions += Prompts::review(DraftHistory::maxTurns);
        }
        current.reviewDraft = drafts.latest();
    }
    return outcome;
}

Outcome InferenceRun::parallelEdits(const QList<ToolValue> &values)
{
    // A turn creates one child, never competing siblings or a chain of partial edits.
    DraftAction batch{DraftAction::Edit, {}, {}};
    for (const auto &value : values) {
        const auto *action = std::get_if<DraftAction>(&value);
        if (!action || action->type != DraftAction::Edit)
            return invalid("error.unexpectedTool");
        if (batch.uuid.isEmpty())
            batch.uuid = action->uuid;
        if (action->uuid != batch.uuid || batch.edits.size() + action->edits.size() > maxDraftEdits)
            return invalid("error.draftArgs");
        batch.edits += action->edits;
    }
    auto outcome = review(std::move(batch));
    auto *reply = std::get_if<ToolReply>(&outcome);
    if (reply && reply->output.contains("edit_number")) {
        // Report the original call and its local edit index, not the flattened index.
        auto number = reply->output["edit_number"].toInt();
        for (qsizetype i = 0; i < values.size(); ++i) {
            const auto count = std::get<DraftAction>(values[i]).edits.size();
            if (number <= count) {
                reply->output["call_number"] = i + 1;
                reply->output["edit_number"] = number;
                break;
            }
            number -= count;
        }
    }
    return outcome;
}

Outcome InferenceRun::finish(QList<ToolValue> values)
{
    LookupOutput output;
    for (auto &value : values) {
        if (auto *translation = std::get_if<Translation>(&value))
            output.translation = std::move(translation->text);
        else if (auto *entry = std::get_if<DictionaryEntry>(&value))
            output.entries.append(std::move(*entry));
        else if (auto *term = std::get_if<GlossaryTranslation>(&value)) {
            output.translation = std::move(term->text);
            output.termUsage = std::move(term->usage);
        } else
            return invalid("error.unexpectedTool");
    }
    if (current.stage != Stage::Writing || output.translation.isEmpty())
        return output;

    using Issue = TranslationConstraints::Issue;
    const auto issue = constraints.check(output.translation);
    if (issue == Issue::None) {
        output.observations = std::move(observations);
        return output;
    }
    const bool source = issue == Issue::Source;
    const auto *reason = source ? "untranslated_source" : "missing_glossary_terms";
    if (corrected)
        return Failure{source ? "error.sourceText" : "error.glossaryMissing", reason, true};
    corrected = true;
    current.prefix.clear();
    segments = 0;
    current.instructions += Prompts::correction(issue);
    return Correction{reason};
}

Failure InferenceRun::invalid(const char *messageId) const
{
    if (current.stage == Stage::Discovery)
        return {"error.glossaryArgs", "invalid_glossary_call"};
    Log::write(Log::Warning, "tools.invalid_response", {{"reason", messageId}});
    return {messageId, "invalid_tool_call"};
}

bool InferenceRun::shortenTurn()
{
    if (current.stage != Stage::Writing || lengthRetries >= 2)
        return false;
    ++lengthRetries;
    if (lengthRetries == 1)
        current.instructions += " An attempt exceeded the output limit and was discarded. "
                                "Resume from the last acknowledged segment, or the beginning if none. "
                                "Use append_translation for a much shorter segment, leaving room for JSON.";
    else
        current.instructions += " Keep the next segment very short.";
    return true;
}

Outcome InferenceRun::advance(const QList<ToolCall> &calls)
{
    auto decoded = current.tools.decode(calls);
    if (!decoded)
        return invalid(decoded.error());

    auto &first = decoded->first();
    switch (current.stage) {
    case Stage::Discovery:
        return discover(std::get<Candidates>(first));
    case Stage::Thinking:
        return think(std::get<ThinkingStep>(first));
    case Stage::Review:
        return decoded->size() == 1 ? review(first) : parallelEdits(*decoded);
    case Stage::Writing:
        if (const auto *search = std::get_if<HistorySearch>(&first)) {
            if (decoded->size() != 1)
                return invalid("error.unexpectedTool");
            current.tools.specs.removeAll(&localHistory());
            current.tools.specs.removeAll(&semanticHistory());
            current.instructions += " History search is complete. Now write the requested output.";
            return *search;
        }
        if (const auto *part = std::get_if<TranslationPart>(&first)) {
            if (decoded->size() != 1)
                return invalid("error.unexpectedTool");
            // Bound the number of billable follow-ups, even for a looping model.
            if (++segments > 64)
                return Failure{"error.segmentLimit", "segment_limit", true};
            current.tools.specs.removeAll(&localHistory());
            current.tools.specs.removeAll(&semanticHistory());
            current.prefix += part->text;
            return ToolReply{{{"saved_segments", segments}, {"next", "Continue without repeating saved text. "
                               "Use write_translation for the final segment."}}};
        }
        if (!current.prefix.isEmpty()) {
            auto translation = std::find_if(decoded->begin(), decoded->end(), [](const ToolValue &v) {
                return std::holds_alternative<Translation>(v);
            });
            if (translation == decoded->end())
                return invalid("error.unexpectedTool");
            std::get<Translation>(*translation).text.prepend(current.prefix);
            current.prefix.clear();
        }
        if (loop)
            return review(first);
        [[fallthrough]];
    case Stage::Dictionary:
    case Stage::Resolution:
        return finish(std::move(*decoded));
    }
    return invalid("error.unexpectedTool");
}
}
