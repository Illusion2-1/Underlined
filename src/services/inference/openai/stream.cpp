#include "stream.h"
#include "core/log.h"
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
}

namespace OpenAI {
Stream::Stream(QNetworkAccessManager &network, const InferenceInput &input, Route route)
    : network(network), codec(input, route), route(route)
{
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
    const auto bytes = QJsonDocument(codec.requestBody()).toJson(QJsonDocument::Compact);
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
    const bool hadPreview = draft.hasText();
    draft = {};
    // A rejected translation cannot remain visible during its replacement turn.
    QPointer<Stream> guard(this);
    if (hadPreview)
        emit previewCleared();
    if (guard)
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
    auto outcome = codec.complete(response);
    if (std::holds_alternative<Inference::Continue>(outcome))
        return restart();
    if (const auto *error = std::get_if<Inference::Failure>(&outcome))
        return fail({qtTrId(error->messageId), error->retryable, error->reason});
    stop();
    emit finished(std::get<LookupOutput>(std::move(outcome)));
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
            changed |= draft.update(event, route, codec.previewMode());
        }
    }
    buffer.remove(0, offset);
    if (end)
        return fail({qtTrId("error.incomplete"), true, "incomplete_stream"});

    // Coalesce all events in a network read into one UI update.
    if (!changed)
        return;
    const auto previewText = draft.takeChangedText();
    if (!previewText.isEmpty())
        emit preview(previewText);
}
}
