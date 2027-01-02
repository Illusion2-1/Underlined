#include "codec.h"
#include "../progress.h"
#include "../stream.h"
#include "core/log.h"
#include "services/providers.h"
#include "../models.h"
#include <QRegularExpression>

namespace {
struct Turn {
    QJsonArray parts;
    Inference::Progress progress;
    QString text;
    QString translation;
    QJsonObject partial;
    qint64 tokens = -1;

    bool appendFragment(const QJsonValue &part);
};

bool Turn::appendFragment(const QJsonValue &part)
{
    const auto call = part["functionCall"];
    if (!call["args"].isUndefined() || part["thought"].toBool()
        || (!call["partialArgs"].isUndefined() && !call["partialArgs"].isArray()))
        return false;
    if (partial.isEmpty()) {
        if (call["name"] != "write_translation" && call["name"] != "append_translation")
            return false;
        partial = part.toObject();
        translation.clear();
    }
    auto function = partial.value("functionCall").toObject();
    for (const auto *key : {"name", "id"}) {
        if (call[key].isUndefined())
            continue;
        if (function.contains(key) && function.value(key) != call[key])
            return false;
        function[key] = call[key];
    }
    if (part["thoughtSignature"].isString())
        partial["thoughtSignature"] = part["thoughtSignature"];
    bool more = call["willContinue"].toBool();
    for (const QJsonValue arg : call["partialArgs"].toArray()) {
        if (arg["jsonPath"] != "$.translation" || !arg["stringValue"].isString())
            return false;
        translation += arg["stringValue"].toString();
        more |= arg["willContinue"].toBool();
    }
    function.remove("partialArgs");
    function.remove("willContinue");
    if (!more)
        function["args"] = QJsonObject{{"translation", translation}};
    partial["functionCall"] = function;
    if (!more) {
        parts.append(partial);
        partial = {};
    }
    return true;
}

class GeminiStream final : public Inference::Stream
{
public:
    GeminiStream(QNetworkAccessManager &network, const InferenceInput &input)
        : Stream(network, input, "gemini", true), codec(input),
          request(input.baseUrl.resolved(QUrl("models/" + input.model + ":streamGenerateContent?alt=sse")))
    {
        request.setRawHeader("x-goog-api-key", input.apiKey.trimmed().toUtf8());
    }

    void startTurn() override { send(request, codec.requestBody(mayReplayExamples()), codec.requestsSummary()); }

private:
    const Inference::InferencePlan &plan() const override { return codec.plan(); }
    void appendOutput(const QJsonObject &output) override { codec.appendOutput(output); }
    QStringList resetTurn() override
    {
        const auto lines = turn.progress.progress(requestNumber());
        turn = {};
        return lines;
    }
    void showPreview() override
    {
        publish(turn.translation.isEmpty() ? turn.text : turn.translation,
                turn.progress.progress(requestNumber()), turn.progress.hasSummary());
    }
    void failResponse(const QJsonObject &response) override;
    void completeJson(const QJsonDocument &response) override;
    bool consume(const QJsonObject &event) override;
    bool observe(const QJsonValue &part);

    Gemini::Codec codec;
    QNetworkRequest request;
    Turn turn;
};

void GeminiStream::failResponse(const QJsonObject &response)
{
    const auto error = response["error"];
    const auto code = error["code"].toInt(metrics.httpStatus);
    const auto status = error["status"].toString();
    if (code == 429 || status == "RESOURCE_EXHAUSTED")
        return fail({qtTrId("error.quota"), false, "quota_exceeded"});
    if (code == 401 || code == 403 || status == "UNAUTHENTICATED" || status == "PERMISSION_DENIED")
        return fail({qtTrId("error.auth"), false, "authorization_failed"});
    if (code == 400 || status == "INVALID_ARGUMENT") {
        for (const QJsonValue detail : error["details"].toArray())
            if (detail["reason"] == "API_KEY_INVALID")
                return fail({qtTrId("error.auth"), false, "authorization_failed"});
        auto message = error["message"].toString().toLower();
        message.remove('_');
        if (codec.streamsTranslation() && (message.contains("streamfunctioncallarguments")
            || (message.contains("stream") && message.contains("function call arguments")))) {
            codec.disableArgumentStreaming();
            return restart("retry_without_argument_streaming", "unsupported_argument_streaming");
        }
        if (message.contains("input token") || message.contains("context length"))
            return fail({qtTrId("error.contextLimit"), false, "context_limit"});
        if (message.contains("api key not valid"))
            return fail({qtTrId("error.auth"), false, "authorization_failed"});
        const bool thinking = message.contains("thinking");
        if (codec.requestsSummary() && (message.contains("includethoughts")
            || message.contains("thought summaries") || (thinking && !codec.requestsEffort()))) {
            codec.disableSummary();
            return restart("retry_without_summary", "unsupported_reasoning_summary");
        }
        if (codec.requestsEffort() && thinking)
            return fail({qtTrId("error.reasoningEffort"), false, "unsupported_reasoning_effort"});
    }
    const auto problem = HttpRequester::error(reply, qtTrId("error.model"));
    if (!problem.message.isEmpty())
        return interrupt(problem);
    if (code >= 500 && code < 600)
        return interrupt({qtTrId("error.server").arg(code), true, "server_error"});
    fail({qtTrId("error.incomplete"), false, "incomplete_response"});
}

bool GeminiStream::observe(const QJsonValue &part)
{
    turn.parts.append(part);
    if (part["thought"].toBool())
        return codec.requestsSummary() && turn.progress.addSummary(part["text"].toString());
    if (part["functionCall"].isObject()) {
        const auto call = part["functionCall"];
        const auto *tool = plan().tools.find(call["name"].toString());
        Log::write(tool ? Log::Info : Log::Warning, "tools.call", trace.context({
            {"output_index", turn.parts.size() - 1}, {"tool", tool ? tool->name : QStringLiteral("unknown")}}));
        if (!tool)
            return false;
        const bool announced = turn.progress.announce(tool->name);
        if ((tool != &Inference::writeTranslation() && tool != &Inference::appendTranslation())
            || plan().preview == Inference::PreviewMode::None)
            return announced;
        turn.translation = call["args"]["translation"].toString();
        return true;
    }
    if (plan().preview == Inference::PreviewMode::WithTextFallback && part["text"].isString()) {
        turn.text += part["text"].toString();
        return true;
    }
    return false;
}

void GeminiStream::completeJson(const QJsonDocument &response)
{
    const auto body = response.object();
    const auto finish = body["candidates"][0]["finishReason"];
    if (body.contains("error") || body["promptFeedback"]["blockReason"].isString()
        || (finish.isString() && finish != "FINISH_REASON_UNSPECIFIED")) {
        consume(body);
        return;
    }
    fail({qtTrId("error.incomplete"), true, "incomplete_response"});
}

bool GeminiStream::consume(const QJsonObject &event)
{
    // Usage snapshots are cumulative for this turn, never deltas.
    turn.tokens = event["usageMetadata"]["totalTokenCount"].toInteger(turn.tokens);
    if (event.contains("error")) {
        measureTokens(turn.tokens);
        failResponse(event);
        return false;
    }
    if (event["promptFeedback"]["blockReason"].isString()) {
        measureTokens(turn.tokens);
        fail({qtTrId("error.incomplete"), false, "blocked_prompt"});
        return false;
    }
    const auto candidates = event["candidates"].toArray();
    if (candidates.isEmpty() && event["usageMetadata"].isObject())
        return false;
    const auto candidate = event["candidates"][0];
    const auto content = candidate["content"];
    if (candidates.size() != 1 || candidate["index"].toInt(0) != 0
        || (!content["role"].isUndefined() && content["role"] != "model")) {
        fail({qtTrId("error.incomplete"), true, "invalid_event"});
        return false;
    }
    bool changed = false;
    for (const QJsonValue part : content["parts"].toArray()) {
        const auto call = part["functionCall"];
        if (call.isObject() && (!turn.partial.isEmpty() || call["partialArgs"].isArray()
                                || call["willContinue"].toBool())) {
            if (!codec.streamsTranslation() || !turn.appendFragment(part)) {
                fail({qtTrId("error.tool"), false, "invalid_tool_call"});
                return false;
            }
            if (call["name"].isString())
                turn.progress.announce(call["name"].toString());
            changed = true;
        } else {
            changed |= observe(part);
        }
    }
    const auto finish = candidate["finishReason"];
    if (finish.isUndefined() || finish == "FINISH_REASON_UNSPECIFIED")
        return changed;
    measureTokens(turn.tokens);
    if (finish == "MAX_TOKENS" && codec.shortenTurn())
        restart("retry_shorter_segment", "output_limit");
    else if (finish != "STOP" || !turn.partial.isEmpty())
        fail({qtTrId("error.incomplete"), finish == "MALFORMED_FUNCTION_CALL", "incomplete_response"});
    else
        advance(codec.complete(turn.parts));
    return false;
}
}

void registerGemini(ApiFactory &factory, QNetworkAccessManager &network)
{
    ApiInfo info{"gemini", "Gemini API (AI Studio)", "GEMINI_API_KEY", "Gemini",
                 "https://generativelanguage.googleapis.com/v1beta"};
    info.models = std::make_shared<Inference::Models>(network, Inference::Models::Gemini);
    info.defaultModel = "gemini-flash-latest";
    factory.addInference(info, [&network](const InferenceInput &input) -> CreatedRequest {
        auto selected = input;
        selected.model = selected.model.trimmed();
        if (selected.model.startsWith("models/"))
            selected.model.remove(0, 7);
        // A model is a single resource ID, never a URL or an arbitrary path.
        static const QRegularExpression modelId(R"(\A[A-Za-z0-9][A-Za-z0-9._-]*\z)");
        if (!modelId.match(selected.model).hasMatch())
            return tl::make_unexpected(qtTrId("error.model"));
        if (!HttpRequester::validKey(input.apiKey))
            return tl::make_unexpected(qtTrId("error.key"));
        return std::unique_ptr<Requester>(new GeminiStream(network, selected));
    }, ApiFactory::defaultInference | Capability::ImageInput);
}
