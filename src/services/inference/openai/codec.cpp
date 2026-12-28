#include "codec.h"
#include "core/domain/types.h"

namespace OpenAI {
bool validNamespace(Route route, const QJsonValue &item)
{
    return route != Route::ChatGpt || item["namespace"].isUndefined() || item["namespace"] == "underlined";
}

Codec::Codec(const InferenceInput &input, Route route)
    : run(input), route(route), model(input.model.trimmed()), effort(input.reasoningEffort)
{
}

QJsonObject Codec::requestBody() const
{
    const auto &plan = run.plan();
    QJsonArray tools;
    for (const auto *tool : plan.tools.specs) {
        tools.append(QJsonObject{{"type", "function"}, {"name", tool->name}, {"strict", true},
                                 {"description", tool->description}, {"parameters", tool->parameters}});
    }
    const bool parallel = tools.size() > 1;
    const QJsonValue choice = parallel || route == Route::ChatGpt
        ? QJsonValue("required")
        : QJsonValue(QJsonObject{{"type", "function"}, {"name", tools.first()["name"]}});
    if (route == Route::ChatGpt) {
        tools = QJsonArray{QJsonObject{{"type", "namespace"}, {"name", "underlined"},
            {"description", "Translation, dictionary and glossary tools."}, {"tools", tools}}};
    }

    QJsonValue content = plan.content;
    if (!plan.toolOutput.isEmpty()) {
        auto replay = history;
        replay.append(QJsonObject{{"type", "function_call_output"}, {"call_id", callId},
                                  {"output", plan.toolOutput}});
        content = replay;
    } else if (!plan.jpeg.isEmpty()) {
        const QJsonArray parts{
            QJsonObject{{"type", "input_text"}, {"text", plan.content}},
            QJsonObject{{"type", "input_image"}, {"image_url", QStringLiteral("data:image/jpeg;base64,")
                        + QString::fromLatin1(plan.jpeg.toBase64())}, {"detail", "high"}}};
        content = QJsonArray{QJsonObject{{"role", "user"}, {"content", parts}}};
    } else if (route == Route::ChatGpt) {
        content = QJsonArray{QJsonObject{{"role", "user"}, {"content", plan.content}}};
    }
    QJsonObject body{{"model", model}, {"input", content}, {"instructions", plan.instructions},
                     {"tools", tools}, {"tool_choice", choice}, {"parallel_tool_calls", parallel},
                     {"store", false}, {"stream", true}};
    if (Settings::effortLevels.contains(effort))
        body["reasoning"] = QJsonObject{{"effort", effort}};
    return body;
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

    const bool replay = run.plan().tools.requiresReply();
    if (replay)
        history = {QJsonObject{{"role", "user"}, {"content", run.plan().content}}};
    QList<Inference::ToolCall> calls;
    for (const QJsonValue item : items) {
        if (item["type"] != "function_call") {
            if (replay && item["type"] == "reasoning")
                history.append(item);
            else if (replay && item["type"] != "message")
                return run.invalid("error.tool");
            continue;
        }
        if (replay) {
            callId = item["call_id"].toString();
            if (callId.isEmpty())
                return run.invalid("error.tool");
            history.append(item);
        }
        // Responses encodes function arguments as JSON inside a string.
        calls.append({item["name"].toString(),
                      QJsonDocument::fromJson(item["arguments"].toString().toUtf8()).object(),
                      item["status"].isUndefined() || item["status"] == "completed"});
    }
    return run.advance(calls);
}
}
