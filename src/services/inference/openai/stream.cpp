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

qint64 measureTokens(RequestUsage &usage, const QJsonDocument &response)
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
    return count;
}
}

namespace OpenAI {
Stream::Stream(QNetworkAccessManager &network, const InferenceInput &input, Route route)
    : network(network), codec(input, route), route(route),
      translating(input.task == InferenceTask::Translation || input.task == InferenceTask::Both)
{
    if (translating && input.history)
        history = std::make_unique<Inference::HistoryLookup>(network, input, metrics);
}

Stream::~Stream()
{
    stop("cancelled");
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
    QJsonArray tools;
    for (const auto *tool : codec.plan().tools.specs)
        tools.append(tool->name);
    trace.start(traceId, metrics.requests, "POST", bytes.size(),
                {{"service", route == Route::ChatGpt ? "chatgpt" : "openai-responses"},
                 {"tools", tools}, {"summary", codec.requestsSummary()}});
    reply = network.post(request, bytes);
    QTimer::singleShot(120000, reply, &QNetworkReply::abort);
    connect(reply, &QIODevice::readyRead, this, [this] { read(false); });
    connect(reply, &QNetworkReply::finished, this, [this] { read(true); });
}

void Stream::stop(const char *outcome, const char *reason)
{
    finishedStream = true;
    if (!reply)
        return;
    QJsonObject details{{"events", events}, {"preview", previewStarted},
                        {"summary_received", summaryStarted || draft.hasSummary()}};
    if (tokens >= 0)
        details["tokens"] = tokens;
    trace.finish(*reply, received, outcome, reason, details);
    reply->disconnect(this);
    if (!reply->isFinished())
        reply->abort();
    reply->deleteLater();
    reply = nullptr;
}

void Stream::restart(const char *outcome, const char *reason)
{
    stop(outcome, reason);
    finishedStream = false;
    startedEvents = false;
    received = 0;
    tokens = -1;
    events = 0;
    previewStarted = false;
    summaryStarted = false;
    buffer.clear();
    data.clear();
    const auto lines = draft.progress(metrics.requests);
    draft = {};
    // Regular corrections clear the preview. Review keeps the last saved version.
    QPointer<Stream> guard(this);
    if (translating)
        emit preview(codec.plan().reviewDraft, lines);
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
    stop("failed", error.reason);
    emit finished(tl::make_unexpected(error.message), error.retryable);
}

void Stream::failResponse(const QJsonObject &response)
{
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
    fail(failure(reply, response));
}

bool Stream::observeItem(const QJsonValue &item, int index, const char *event)
{
    const Inference::ToolSpec *tool = nullptr;
    if (item["type"] == "function_call") {
        if (validNamespace(route, item))
            tool = codec.plan().tools.find(item["name"].toString());
        if (event) {
            auto fields = trace.context();
            fields["output_index"] = index;
            fields["tool"] = tool ? tool->name : QStringLiteral("unknown");
            fields["argument_chars"] = item["arguments"].toString().size();
            Log::write(tool ? Log::Info : Log::Warning, event, fields);
        }
    }
    return translating && draft.item(item, index, tool, codec.plan().preview);
}

void Stream::complete(const QJsonDocument &response)
{
    tokens = measureTokens(metrics, response);
    // Some gateways only report calls in the terminal event (or a single JSON response).
    const auto items = response["output"].toArray();
    for (int i = 0; i < items.size(); ++i)
        observeItem(items.at(i), i, "tools.call");
    const auto previous = codec.plan().reviewDraft;
    auto outcome = codec.complete(response);
    if (const auto *search = std::get_if<Inference::HistorySearch>(&outcome)) {
        stop("tool_reply");
        finishedStream = false;
        history->start(*search, [this](const HistoryReport &report) {
            if (finishedStream)
                return;
            QJsonArray examples;
            for (const auto &row : report.examples)
                examples.append(QJsonObject{{"source", row.source}, {"translation", row.translation}});
            codec.appendOutput({{"examples", examples}});
            QPointer<Stream> guard(this);
            emit historySearched(report);
            if (guard)
                restart("tool_reply");
        });
        return;
    }
    if (const auto *tool = std::get_if<Inference::ToolReply>(&outcome)) {
        if (previous != codec.plan().reviewDraft)
            Log::write(Log::Debug, "stream.draft_updated", trace.context({
                {"initial", previous.isEmpty()}, {"utf16_units", codec.plan().reviewDraft.size()}}));
        return restart("tool_reply", tool->reason);
    }
    if (const auto *correction = std::get_if<Inference::Correction>(&outcome))
        return restart("correction", correction->reason);
    if (const auto *error = std::get_if<Inference::Failure>(&outcome))
        return fail({qtTrId(error->messageId), error->retryable, error->reason});
    stop("completed");
    emit finished(std::get<LookupOutput>(std::move(outcome)));
}

void Stream::read(bool end)
{
    const auto bytes = reply->isReadable() ? reply->readAll() : QByteArray{};
    if (!bytes.isEmpty())
        trace.firstByte();
    received += bytes.size();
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
            ++events;
            const auto type = event["type"].toString();
            if (type == "response.completed")
                return complete(QJsonDocument(event["response"].toObject()));
            if (type == "response.failed" || type == "response.incomplete" || type == "error") {
                auto fields = trace.context();
                fields["reason"] = type;
                Log::write(Log::Debug, "stream.failed", fields);
                const auto response = event["response"].toObject();
                tokens = measureTokens(metrics, QJsonDocument(response));
                return failResponse(response.isEmpty() ? event : response);
            }
            if (type.isEmpty())
                return fail({qtTrId("error.incomplete"), true, "invalid_event"});
            if (type == "response.output_item.added" || type == "response.output_item.done")
                changed |= observeItem(event["item"], event["output_index"].toInt(-1),
                                       type == "response.output_item.added" ? "tools.call_started" : nullptr);
            else if (translating)
                changed |= draft.update(event, codec.plan().preview);
        }
    }
    buffer.remove(0, offset);
    if (end)
        return fail({qtTrId("error.incomplete"), true, "incomplete_stream"});

    // Coalesce all events in a network read into one UI update.
    if (!changed)
        return;
    if (draft.hasSummary() && !summaryStarted) {
        summaryStarted = true;
        Log::write(Log::Debug, "stream.summary_started", trace.context());
    }
    const auto text = draft.translation();
    if (!text.isEmpty() && !previewStarted) {
        previewStarted = true;
        Log::write(Log::Debug, "stream.preview_started", trace.context());
    }
    emit preview(text.isEmpty() ? codec.plan().reviewDraft : text, draft.progress(metrics.requests));
}
}
