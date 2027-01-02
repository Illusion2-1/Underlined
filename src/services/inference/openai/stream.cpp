#include "stream.h"
#include "core/log.h"

namespace {
qint64 tokenCount(const QJsonDocument &response)
{
    const auto tokens = response["usage"];
    auto count = tokens["total_tokens"].toInteger(-1);
    const auto input = tokens["input_tokens"].toInteger(-1);
    const auto output = tokens["output_tokens"].toInteger(-1);
    if (count < 0 && input >= 0 && output >= 0 && input <= INT64_MAX - output)
        count = input + output;
    return count;
}
}

namespace OpenAI {
Stream::Stream(QNetworkAccessManager &network, const InferenceInput &input, Route route)
    : Inference::Stream(network, input, route == Route::ChatGpt ? "chatgpt" : "openai-responses",
                        route == Route::ApiKey), codec(input, route), route(route)
{
}

QStringList Stream::resetTurn()
{
    const auto lines = draft.progress(requestNumber());
    draft = {};
    return lines;
}

void Stream::showPreview()
{
    publish(draft.translation(), draft.progress(requestNumber()), draft.hasSummary());
}

Stream::Failure Stream::failure(QNetworkReply *reply, const QJsonObject &error)
{
    const auto failure = HttpRequester::error(reply);
    if (!failure.message.isEmpty())
        return failure;
    const auto code = error["error"]["code"].toString(error["code"].toString());
    if (code == "rate_limit_exceeded" || code == "insufficient_quota")
        return {qtTrId("error.quota"), false, "quota_exceeded"};
    return {qtTrId("error.incomplete"), code == "server_error", "incomplete_response"};
}

void Stream::failResponse(const QJsonObject &response)
{
    if (response["incomplete_details"]["reason"] == "max_output_tokens" && codec.shortenTurn())
        return restart("retry_shorter_segment", "output_limit");
    if (response["error"]["code"] == "context_length_exceeded")
        return fail({qtTrId("error.contextLimit"), false, "context_limit"});
    const auto param = response["error"]["param"].toString(response["param"].toString());
    if (metrics.httpStatus == 400 || metrics.httpStatus == 422 || metrics.httpStatus == 200) {
        const auto message = response["error"]["message"].toString(response["message"].toString());
        const bool summary = param == "reasoning.summary" || param == "reasoning[summary]"
            || (param == "reasoning" && !codec.requestsEffort())
            || (param.isEmpty() && message.contains("reasoning.summary"));
        if (codec.requestsSummary() && summary) {
            codec.disableSummary();
            return restart("retry_without_summary", "unsupported_reasoning_summary");
        }
        if (param == "reasoning.effort" || param == "reasoning")
            return fail({qtTrId("error.reasoningEffort"), false, "unsupported_reasoning_effort"});
    }
    interrupt(failure(reply, response));
}

bool Stream::observeItem(const QJsonValue &item, int index, const char *event)
{
    const Inference::ToolSpec *tool = nullptr;
    if (item["type"] == "function_call") {
        if (validNamespace(route, item))
            tool = plan().tools.find(item["name"].toString());
        if (event) {
            auto fields = trace.context();
            fields["output_index"] = index;
            fields["tool"] = tool ? tool->name : QStringLiteral("unknown");
            fields["argument_chars"] = item["arguments"].toString().size();
            Log::write(tool ? Log::Info : Log::Warning, event, fields);
        }
    }
    return translating && draft.item(item, index, tool, plan().preview);
}

void Stream::completeJson(const QJsonDocument &response)
{
    measureTokens(tokenCount(response));
    if (response["status"] == "incomplete" && response["incomplete_details"]["reason"] == "max_output_tokens")
        return failResponse(response.object());
    // Some gateways only report calls in the terminal event (or a single JSON response).
    const auto items = response["output"].toArray();
    for (int i = 0; i < items.size(); ++i)
        observeItem(items.at(i), i, "tools.call");
    advance(codec.complete(response));
}

bool Stream::consume(const QJsonObject &event)
{
    const auto type = event["type"].toString();
    if (type == "response.completed") {
        completeJson(QJsonDocument(event["response"].toObject()));
    } else if (type == "response.failed" || type == "response.incomplete" || type == "error") {
        Log::write(Log::Debug, "stream.failed", trace.context({{"reason", type}}));
        const auto response = event["response"].toObject();
        measureTokens(tokenCount(QJsonDocument(response)));
        failResponse(response.isEmpty() ? event : response);
    } else if (type.isEmpty()) {
        fail({qtTrId("error.incomplete"), true, "invalid_event"});
    } else if (type == "response.output_item.added" || type == "response.output_item.done") {
        return observeItem(event["item"], event["output_index"].toInt(-1),
                           type == "response.output_item.added" ? "tools.call_started" : nullptr);
    } else if (translating) {
        return draft.update(event, plan().preview);
    }
    return false;
}
}
