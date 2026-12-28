#include "stream.h"
#include "core/log.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <QTimer>

namespace {
Quota rate(const QNetworkReply &reply, const QByteArray &unit)
{
    bool hasLimit, hasRemaining;
    const auto limit = reply.rawHeader("x-ratelimit-limit-" + unit).toLongLong(&hasLimit);
    const auto remaining = reply.rawHeader("x-ratelimit-remaining-" + unit).toLongLong(&hasRemaining);
    if (!hasLimit || !hasRemaining || remaining < 0 || remaining > limit)
        return {};
    return {limit - remaining, limit};
}

void measureTokens(RequestUsage &usage, const QJsonDocument &response)
{
    const auto tokens = response["usage"];
    auto count = tokens["total_tokens"].toInteger(-1);
    const auto input = tokens["input_tokens"].toInteger(-1);
    const auto output = tokens["output_tokens"].toInteger(-1);
    if (count < 0 && input >= 0 && output >= 0 && input <= INT64_MAX - output)
        count = input + output;
    if (count >= 0 && usage.tokens <= INT64_MAX - count) {
        usage.tokens = qMax<qint64>(0, usage.tokens) + count;
        ++usage.tokenReports;
    }
}

// Only expose a string from write_translation. Close the unfinished string locally
// for Qt's JSON decoder, leaving split escapes for the next chunk.
QString translationPrefix(const QString &arguments)
{
    static const QRegularExpression prefix(R"(^\s*\{\s*"translation"\s*:\s*")");
    const auto match = prefix.match(arguments);
    if (!match.hasMatch())
        return {};
    const auto begin = match.capturedEnd();
    auto end = begin;
    while (end < arguments.size() && arguments[end] != '"') {
        if (arguments[end] != '\\') {
            ++end;
            continue;
        }
        const auto length = end + 1 < arguments.size() && arguments[end + 1] == 'u' ? 6 : 2;
        if (end + length > arguments.size())
            break;
        end += length;
    }
    const auto json = "[\"" + arguments.mid(begin, end - begin).toUtf8() + "\"]";
    auto value = QJsonDocument::fromJson(json)[0].toString();
    if (!value.isEmpty() && value.back().isHighSurrogate())
        value.chop(1);
    return value;
}
}

namespace OpenAI {
Stream::Stream(QNetworkAccessManager &network, const InferenceInput &input, Route route)
    : network(network), body(requestBody(input)), task(input.task), route(route)
{
    if (input.glossary.enabled && (task == InferenceTask::Translation || task == InferenceTask::Both)) {
        glossary = std::make_unique<GlossaryTurn>(input);
        checking = true;
    }
}

Stream::~Stream()
{
    stop();
}

void Stream::post(QNetworkRequest request)
{
    if (finishedStream)
        return;
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Accept", "text/event-stream");
    request.setRawHeader("User-Agent", "Underlined/0.1");
    request.setTransferTimeout(45000);
    auto payload = checking ? glossary->discovery(body) : body;
    if (route == Route::ChatGpt) {
        if (payload["input"].isString())
            payload["input"] = QJsonArray{QJsonObject{{"role", "user"}, {"content", payload.value("input")}}};
        payload["tool_choice"] = "required";
        payload["tools"] = QJsonArray{QJsonObject{{"type", "namespace"}, {"name", "underlined"},
            {"description", "Translation, dictionary and glossary tools."}, {"tools", payload.value("tools")}}};
    }
    const auto bytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    if (metrics.sent)
        ++metrics.requests;
    metrics.sent += bytes.size();
    Log::write(Log::Debug, route == Route::ChatGpt ? "chatgpt.stream_started" : "openai.stream_started",
               {{"sent_bytes", bytes.size()}});
    reply = network.post(request, bytes);
    QTimer::singleShot(120000, reply, &QNetworkReply::abort);
    connect(reply, &QIODevice::readyRead, this, [this] { read(false); });
    connect(reply, &QNetworkReply::finished, this, [this] { read(true); });
}

void Stream::stop()
{
    finishedStream = true;
    if (!reply)
        return;
    reply->disconnect(this);
    if (!reply->isFinished())
        reply->abort();
    reply->deleteLater();
    reply = nullptr;
}

void Stream::restart()
{
    stop();
    finishedStream = false;
    startedEvents = false;
    buffer.clear();
    data.clear();
    translationIndex = -1;
    translationId.clear();
    arguments.clear();
    text.clear();
    summary.clear();
    lastPreview.clear();
    start();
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

void Stream::fail(Failure error)
{
    if (finishedStream)
        return;
    metrics.failureReason = error.reason;
    stop();
    emit finished(tl::make_unexpected(error.message), error.retryable);
}

void Stream::failResponse(const QJsonObject &response)
{
    const auto param = response["error"]["param"].toString(response["param"].toString());
    if ((metrics.httpStatus == 400 || metrics.httpStatus == 422 || metrics.httpStatus == 200)
        && (param == "reasoning.effort" || param == "reasoning"))
        return fail({qtTrId("error.reasoningEffort"), false, "unsupported_reasoning_effort"});
    fail(failure(reply, response));
}

void Stream::complete(const QJsonDocument &response)
{
    measureTokens(metrics, response);
    if (route == Route::ChatGpt) {
        for (const QJsonValue item : response["output"].toArray()) {
            if (item["type"] == "function_call" && !item["namespace"].isUndefined()
                && item["namespace"] != "underlined")
                return fail({qtTrId("error.unexpectedTool"), false, "unexpected_namespace"});
        }
    }
    if (checking) {
        if (!glossary->apply(response, body))
            return fail({qtTrId("error.glossaryArgs"), false, "invalid_glossary_call"});
        checking = false;
        return restart();
    }
    auto result = readToolCalls(response, task);
    if (result && glossary && !result->translation.isEmpty()) {
        if (!glossary->accepts(result->translation)) {
            if (corrected)
                return fail({qtTrId("error.glossaryMissing"), true, "missing_glossary_terms"});
            corrected = true;
            body["instructions"] = body["instructions"].toString()
                + " Your last attempt missed a required term. Check every value in translations and every "
                  "string in keep_verbatim appears exactly in write_translation, including capitalization.";
            return restart();
        }
        result->observations = std::move(glossary->observations);
    }
    stop();
    if (!result)
        metrics.failureReason = "invalid_tool_call";
    emit finished(std::move(result));
}

bool Stream::updatePreview(const QJsonObject &event)
{
    if (checking || task == InferenceTask::Dictionary || task == InferenceTask::Glossary)
        return false;
    const auto type = event["type"].toString();
    if (glossary && (type == "response.output_text.delta" || type == "response.reasoning_summary_text.delta"))
        return false;
    if (type == "response.output_text.delta") {
        text += event["delta"].toString();
        return true;
    }
    if (type == "response.reasoning_summary_text.delta") {
        summary += event["delta"].toString();
        return true;
    }

    const auto index = event["output_index"].toInt(-1);
    if (type == "response.output_item.added" || type == "response.output_item.done") {
        const auto item = event["item"];
        if (item["type"] != "function_call" || item["name"] != "write_translation"
            || (route == Route::ChatGpt && !item["namespace"].isUndefined() && item["namespace"] != "underlined"))
            return false;
        translationIndex = index;
        translationId = item["id"].toString();
        arguments = item["arguments"].toString();
        return true;
    }

    // Parallel dictionary calls can interleave their argument events with the translation.
    if (type != "response.function_call_arguments.delta" && type != "response.function_call_arguments.done")
        return false;
    const auto id = event["item_id"].toString();
    if (id.isEmpty() || translationId.isEmpty()) {
        if (index < 0 || index != translationIndex)
            return false;
    } else if (id != translationId || (index >= 0 && translationIndex >= 0 && index != translationIndex)) {
        return false;
    }
    if (type == "response.function_call_arguments.delta")
        arguments += event["delta"].toString();
    else
        arguments = event["arguments"].toString();
    return true;
}

void Stream::read(bool end)
{
    const auto bytes = reply->isReadable() ? reply->readAll() : QByteArray{};
    metrics.received += bytes.size();
    buffer += bytes;
    metrics.httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    metrics.networkError = reply->error();
    if (route == Route::ApiKey) {
        metrics.quotas.requests = rate(*reply, "requests");
        metrics.quotas.tokens = rate(*reply, "tokens");
    }
    if (metrics.httpStatus != 200 || reply->error() != QNetworkReply::NoError) {
        if (end)
            failResponse(QJsonDocument::fromJson(buffer).object());
        return;
    }
    // Some BYOK gateways ignore stream=true. Accept their single complete JSON
    // response without issuing another request. SIWC always requires the terminal SSE event.
    if (!startedEvents && route == Route::ApiKey && QByteArrayView(buffer).trimmed().startsWith('{')) {
        if (end)
            complete(QJsonDocument::fromJson(buffer));
        return;
    }

    // Split only complete SSE lines so a UTF-8 sequence may span network reads.
    qsizetype offset = 0;
    bool changed = false;
    while (true) {
        const auto newline = buffer.indexOf('\n', offset);
        if (newline < 0)
            break;
        const auto line = buffer.mid(offset, newline - offset).trimmed();
        offset = newline + 1;
        if (line.startsWith("data:")) {
            startedEvents = true;
            if (!data.isEmpty())
                data += '\n';
            data += line.mid(5).trimmed();
        } else if (line.isEmpty() && !data.isEmpty()) {
            const auto event = QJsonDocument::fromJson(data).object();
            data.clear();
            const auto type = event["type"].toString();
            if (type == "response.completed")
                return complete(QJsonDocument(event["response"].toObject()));
            if (type == "response.failed" || type == "response.incomplete" || type == "error") {
                Log::write(Log::Debug, route == Route::ChatGpt ? "chatgpt.stream_failed" : "openai.stream_failed",
                           {{"reason", type}});
                const auto response = event["response"].toObject();
                measureTokens(metrics, QJsonDocument(response));
                return failResponse(response.isEmpty() ? event : response);
            }
            if (type.isEmpty())
                return fail({qtTrId("error.incomplete"), true, "invalid_event"});
            changed |= updatePreview(event);
        }
    }
    buffer.remove(0, offset);
    if (end)
        return fail({qtTrId("error.incomplete"), true, "incomplete_stream"});

    // Coalesce all events in a network read into one UI update.
    if (!changed)
        return;
    auto previewText = translationPrefix(arguments);
    if (previewText.isEmpty())
        previewText = text.isEmpty() ? summary : text;
    if (!previewText.isEmpty() && previewText != lastPreview) {
        lastPreview = previewText;
        emit preview(previewText);
    }
}
}
