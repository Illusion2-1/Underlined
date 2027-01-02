#include "codec.h"
#include "core/domain/types.h"
#include <QSet>

namespace OpenAI {
bool validNamespace(Route route, const QJsonValue &item)
{
    return route != Route::ChatGpt || item["namespace"].isUndefined() || item["namespace"] == "underlined";
}

Codec::Codec(const InferenceInput &input, Route route)
    : run(input), route(route), model(input.model.trimmed()),
      effort(Settings::effortLevels.contains(input.reasoningEffort) ? input.reasoningEffort : QString{}),
      summary(input.wantsSummary())
{
}

QJsonObject Codec::requestBody(bool includeExamples) const
{
    const auto &plan = run.plan();
    QJsonArray tools;
    for (const auto *tool : plan.tools.specs) {
        tools.append(QJsonObject{{"type", "function"}, {"name", tool->name}, {"strict", true},
                                 {"description", tool->description}, {"parameters", tool->parameters}});
    }
    const QJsonValue choice = tools.size() > 1 || route == Route::ChatGpt
        ? QJsonValue("required")
        : QJsonValue(QJsonObject{{"type", "function"}, {"name", tools.first()["name"]}});
    if (route == Route::ChatGpt) {
        tools = QJsonArray{QJsonObject{{"type", "namespace"}, {"name", "underlined"},
            {"description", "Translation, dictionary and glossary tools."}, {"tools", tools}}};
    }

    QJsonValue content = plan.content;
    if (!includeExamples && examplesIndex >= 0) {
        auto replay = history;
        auto result = replay.at(examplesIndex).toObject();
        result["output"] = R"({"examples":[]})";
        replay[examplesIndex] = result;
        content = replay;
    } else if (!history.isEmpty()) {
        content = history;
    } else if (route == Route::ChatGpt || !plan.jpeg.isEmpty())
        content = QJsonArray{userMessage()};
    QJsonObject body{{"model", model}, {"input", content}, {"instructions", plan.instructions},
                     {"tools", tools}, {"tool_choice", choice}, {"parallel_tool_calls", plan.tools.parallel},
                     {"store", false}, {"stream", true}};
    if (route == Route::ApiKey && plan.outputLimit)
        body["max_output_tokens"] = plan.outputLimit;
    QJsonObject reasoning;
    if (requestsEffort())
        reasoning["effort"] = effort;
    if (summary)
        reasoning["summary"] = "auto";
    if (!reasoning.isEmpty())
        body["reasoning"] = reasoning;
    return body;
}

QJsonObject Codec::userMessage() const
{
    const auto &plan = run.plan();
    QJsonValue content = plan.content;
    if (!plan.jpeg.isEmpty()) {
        content = QJsonArray{
            QJsonObject{{"type", "input_text"}, {"text", plan.content}},
            QJsonObject{{"type", "input_image"}, {"image_url", QStringLiteral("data:image/jpeg;base64,")
                        + QString::fromLatin1(plan.jpeg.toBase64())}, {"detail", "high"}}};
    }
    return {{"role", "user"}, {"content", content}};
}

Inference::Outcome Codec::complete(const QJsonDocument &response)
{
    const auto items = response["output"].toArray();
    if (route == Route::ChatGpt) {
        for (const QJsonValue item : items)
            if (item["type"] == "function_call" && !validNamespace(route, item))
                return Inference::Failure{"error.unexpectedTool", "unexpected_namespace"};
    }
    if (response["status"] != "completed")
        return run.invalid("error.incomplete");

    QList<Inference::ToolCall> calls;
    QStringList callIds;
    bool unexpected = false;
    for (const QJsonValue item : items) {
        if (item["type"] != "function_call") {
            if (item["type"] != "reasoning" && item["type"] != "message")
                unexpected = true;
            continue;
        }
        callIds.append(item["call_id"].toString());
        calls.append({item["name"].toString(),
                      QJsonDocument::fromJson(item["arguments"].toString().toUtf8()).object(),
                      item["status"].isUndefined() || item["status"] == "completed"});
    }
    // Parallel edits need distinct replay IDs before any draft changes.
    const bool invalidHistory = unexpected || callIds.isEmpty() || callIds.contains(QString{})
        || (callIds.size() > 1 && QSet<QString>(callIds.cbegin(), callIds.cend()).size() != callIds.size());
    const bool parallelReview = run.plan().stage == Inference::Stage::Review && calls.size() > 1;
    const bool append = calls.size() == 1 && calls.first().name == Inference::appendTranslation().name;
    if ((run.plan().isPreparation() || parallelReview || append) && invalidHistory)
        return run.invalid("error.tool");

    // Retain the original text or image once. Corrections reuse the last clean
    // history and never replay a rejected final translation as a tool call.
    auto outcome = run.advance(calls);
    if (segmentStart >= 0 && std::holds_alternative<Inference::Correction>(outcome)) {
        while (history.size() > segmentStart)
            history.removeLast();
        segmentStart = -1;
    }
    const auto *reply = std::get_if<Inference::ToolReply>(&outcome);
    if (reply || std::holds_alternative<Inference::HistorySearch>(outcome)) {
        if (invalidHistory)
            return run.invalid("error.tool");
        if (segmentStart < 0 && !run.plan().prefix.isEmpty())
            segmentStart = history.size();
        if (history.isEmpty())
            history.append(userMessage());
        for (const QJsonValue item : items)
            if (item["type"] == "reasoning" || item["type"] == "function_call")
                history.append(item);
        pendingCalls = std::move(callIds);
        if (reply)
            appendOutput(reply->output);
    }
    return outcome;
}

void Codec::appendOutput(const QJsonObject &output)
{
    if (output.contains("examples"))
        examplesIndex = history.size();
    // Parallel edits share a single atomic result, but Responses needs one output per call.
    const auto text = QString::fromUtf8(QJsonDocument(output).toJson(QJsonDocument::Compact));
    for (const auto &id : pendingCalls)
        history.append(QJsonObject{{"type", "function_call_output"}, {"call_id", id}, {"output", text}});
    pendingCalls.clear();
}
}
