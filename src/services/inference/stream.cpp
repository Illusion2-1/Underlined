#include "stream.h"
#include "core/log.h"
#include "services/network/http.h"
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

constexpr int maxRetries = 2;

int retryDelay(const QNetworkReply &reply, int retries)
{
    if (retries >= maxRetries)
        return 0;
    const auto status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 0 || status == 200) {
        switch (reply.error()) {
        case QNetworkReply::NoError: // Interrupted SSE or a provider-reported server error.
        case QNetworkReply::TimeoutError:
        case QNetworkReply::OperationCanceledError: // Qt transfer timeout; explicit cancellation disconnects first.
        case QNetworkReply::RemoteHostClosedError:
        case QNetworkReply::TemporaryNetworkFailureError:
        case QNetworkReply::NetworkSessionFailedError:
        case QNetworkReply::HostNotFoundError:
        case QNetworkReply::ConnectionRefusedError:
            break;
        default:
            return 0;
        }
    } else if (status != 408 && status != 500 && status != 502 && status != 503 && status != 504) {
        return 0;
    }
    const int delay = 1000 << retries;
    if (!reply.hasRawHeader("Retry-After"))
        return delay;
    bool ok;
    const int seconds = reply.rawHeader("Retry-After").toInt(&ok);
    // Leave long or unrecognized server delays to manual retry rather than retrying early.
    return ok && seconds >= 0 && seconds <= 60 ? qMax(delay, seconds * 1000) : 0;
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
    closeReply("cancelled");
}

void Stream::start()
{
    if (canResume()) {
        previousRequests += metrics.requests;
        retries = 0;
        metrics = {};
    } else if (state != State::Ready)
        return;
    state = State::Running;
    startTurn();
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
    if (state != State::Running)
        return;
    request.setRawHeader("Accept", "text/event-stream");
    const auto bytes = QJsonDocument(body).toJson(QJsonDocument::Compact);
    if (metrics.sent)
        ++metrics.requests;
    metrics.sent += bytes.size();
    QJsonArray tools;
    for (const auto *tool : plan().tools.specs)
        tools.append(tool->name);
    trace.start(traceId, requestNumber(), "POST", bytes.size(),
                {{"service", service}, {"tools", tools}, {"summary", summary}});
    reply = Http::send(network, request, translating ? Http::translationStream : Http::stream, bytes);
    connect(reply, &QIODevice::readyRead, this, [this] { read(false); });
    connect(reply, &QNetworkReply::finished, this, [this] { read(true); });
}

void Stream::closeReply(const char *outcome, const char *reason)
{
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

QStringList Stream::clearAttempt()
{
    responseBody = {};
    received = 0;
    tokens = -1;
    events = 0;
    previewStarted = false;
    summaryStarted = false;
    return resetTurn();
}

void Stream::restart(const char *outcome, const char *reason)
{
    closeReply(outcome, reason);
    retries = 0;
    const auto lines = clearAttempt();
    // Regular corrections clear the preview. Review keeps the last saved version.
    QPointer<Stream> guard(this);
    if (translating)
        emit preview(plan().preview == PreviewMode::None ? plan().reviewDraft : plan().prefix, lines);
    if (guard && state == State::Running)
        startTurn();
}

void Stream::interrupt(Failure error)
{
    if (!error.retryable || plan().stage != Stage::Review)
        return fail(error);

    // Only complete tool calls enter the codec history. Drop the partial response,
    // not the draft, its UUIDs or the remaining review budget.
    const int delay = retryDelay(*reply, retries);
    if (!delay)
        return fail(error, true);
    closeReply("retry_review", error.reason);
    clearAttempt();
    ++retries;
    QTimer::singleShot(delay, Qt::PreciseTimer, this, [this] {
        if (state == State::Running)
            startTurn();
    });
    const auto progress = qtTrId("result.retryReview") + QString(" (%1/%2)").arg(retries).arg(maxRetries);
    emit preview(plan().reviewDraft, {progress});
}

void Stream::fail(Failure error, bool pause)
{
    if (state == State::Finished || state == State::Paused) {
        // An account change invalidates even a paused review.
        state = State::Finished;
        return;
    }
    state = pause ? State::Paused : State::Finished;
    metrics.failureReason = error.reason;
    closeReply("failed", error.reason);
    if (pause) {
        clearAttempt();
        error.message += "\n" + qtTrId("error.reviewPaused");
    }
    emit finished(tl::make_unexpected(error.message), error.retryable);
}

void Stream::advance(Outcome outcome)
{
    if (const auto *search = std::get_if<Inference::HistorySearch>(&outcome)) {
        closeReply("tool_reply");
        history->start(*search, [this](const HistoryReport &report) {
            if (state != State::Running)
                return;
            if (report.tool.isEmpty()) {
                appendOutput({{"examples", QJsonArray{}}});
                return restart("tool_reply", "history_invalidated");
            }
            QJsonArray examples;
            for (const auto &row : report.examples) {
                examples.append(QJsonObject{{"source", row.source}, {"translation", row.translation},
                    {"source_language", row.from}, {"user_edited", row.edited}, {"truncated", row.truncated},
                    {"rating", row.rating ? QJsonValue(row.rating) : QJsonValue(QJsonValue::Null)}});
            }
            appendOutput({{"query", report.query}, {"target_language", report.target},
                          {"search", report.fallback || report.tool == localHistory().name ? "local" : "semantic"},
                          {"examples", examples}});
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
    state = State::Finished;
    closeReply("completed");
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
        return interrupt({qtTrId("error.incomplete"), true, "incomplete_stream"});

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
    const auto visible = plan().preview == PreviewMode::None ? plan().reviewDraft : plan().prefix + text;
    emit preview(visible, lines);
}
}
