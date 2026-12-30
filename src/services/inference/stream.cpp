#include "stream.h"
#include "core/log.h"
#include <QJsonArray>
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

}

namespace Inference {
Stream::Stream(QNetworkAccessManager &network, const InferenceInput &input, const QString &service, bool apiKey)
    : translating(input.translates()),
      network(network), service(service), apiKey(apiKey)
{
    if (input.canSearchHistory())
        history = std::make_unique<Inference::HistoryLookup>(network, input, metrics);
}

Stream::~Stream()
{
    stop("cancelled");
}

void Stream::measureTokens(qint64 count)
{
    tokens = count;
    if (count >= 0 && metrics.tokens <= INT64_MAX - count) {
        metrics.tokens = qMax<qint64>(0, metrics.tokens) + count;
        ++metrics.tokenReports;
    }
}

void Stream::send(QNetworkRequest request, const QJsonObject &body, bool summary)
{
    if (finishedStream)
        return;
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Accept", "text/event-stream");
    request.setRawHeader("User-Agent", "Underlined/0.1");
    request.setTransferTimeout(45000);
    const auto bytes = QJsonDocument(body).toJson(QJsonDocument::Compact);
    if (metrics.sent)
        ++metrics.requests;
    metrics.sent += bytes.size();
    QJsonArray tools;
    for (const auto *tool : plan().tools.specs)
        tools.append(tool->name);
    trace.start(traceId, metrics.requests, "POST", bytes.size(),
                {{"service", service}, {"tools", tools}, {"summary", summary}});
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
                        {"summary_received", summaryStarted}};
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
    responseBody = {};
    received = 0;
    tokens = -1;
    events = 0;
    previewStarted = false;
    summaryStarted = false;
    const auto lines = resetTurn();
    // Regular corrections clear the preview. Review keeps the last saved version.
    QPointer<Stream> guard(this);
    if (translating)
        emit preview(plan().reviewDraft, lines);
    if (guard)
        start();
}

void Stream::fail(Failure error)
{
    if (finishedStream)
        return;
    metrics.failureReason = error.reason;
    stop("failed", error.reason);
    emit finished(tl::make_unexpected(error.message), error.retryable);
}

void Stream::advance(Outcome outcome)
{
    if (const auto *search = std::get_if<Inference::HistorySearch>(&outcome)) {
        stop("tool_reply");
        finishedStream = false;
        history->start(*search, [this](const HistoryReport &report) {
            if (finishedStream)
                return;
            QJsonArray examples;
            for (const auto &row : report.examples)
                examples.append(QJsonObject{{"source", row.source}, {"translation", row.translation}});
            appendOutput({{"examples", examples}});
            QPointer<Stream> guard(this);
            emit historySearched(report);
            if (guard)
                restart("tool_reply");
        });
        return;
    }
    if (const auto *tool = std::get_if<Inference::ToolReply>(&outcome)) {
        if (previousDraft != plan().reviewDraft) {
            Log::write(Log::Debug, "stream.draft_updated", trace.context({
                {"initial", previousDraft.isEmpty()}, {"utf16_units", plan().reviewDraft.size()}}));
            previousDraft = plan().reviewDraft;
        }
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
    responseBody.append(bytes);
    metrics.httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    metrics.networkError = reply->error();
    if (apiKey) {
        metrics.quotas.requests = rate(*reply, "requests");
        metrics.quotas.tokens = rate(*reply, "tokens");
    }
    if (metrics.httpStatus != 200 || reply->error() != QNetworkReply::NoError) {
        if (end)
            failResponse(responseBody.json().object());
        return;
    }
    // Some BYOK gateways ignore stream=true. Accept their single complete JSON
    // response without issuing another request. SIWC always requires the terminal SSE event.
    if (apiKey && responseBody.looksLikeJson()) {
        if (end)
            completeJson(responseBody.json());
        return;
    }

    bool changed = false;
    while (const auto event = responseBody.nextEvent()) {
        ++events;
        if (event->isEmpty())
            return fail({qtTrId("error.incomplete"), true, "invalid_event"});
        // A terminal event can synchronously start another turn or destroy this request.
        QPointer<Stream> guard(this);
        const auto turn = reply.data();
        changed |= consume(*event);
        if (!guard || reply != turn)
            return;
    }
    if (end)
        return fail({qtTrId("error.incomplete"), true, "incomplete_stream"});

    // Coalesce all events in a network read into one UI update.
    if (changed && translating)
        showPreview();
}

void Stream::publish(const QString &text, const QStringList &lines, bool summary)
{
    if (summary && !summaryStarted) {
        summaryStarted = true;
        Log::write(Log::Debug, "stream.summary_started", trace.context());
    }
    if (!text.isEmpty() && !previewStarted) {
        previewStarted = true;
        Log::write(Log::Debug, "stream.preview_started", trace.context());
    }
    emit preview(text.isEmpty() ? plan().reviewDraft : text, lines);
}
}
