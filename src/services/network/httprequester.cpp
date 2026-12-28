#include "httprequester.h"
#include "core/log.h"
#include <QJsonObject>
#include <QTimer>
#include <utility>

bool HttpRequester::validKey(const QString &key)
{
    if (!key.trimmed().isEmpty() && !key.contains('\n') && !key.contains('\r'))
        return true;
    Log::write(Log::Warning, "http.invalid_key", {{"missing", key.trimmed().isEmpty()}});
    return false;
}

CreatedRequest HttpRequester::postJson(QNetworkAccessManager &network, const QUrl &url,
                                       const QByteArray &scheme, const QString &key,
                                       const QJsonObject &data, Parser parse)
{
    if (!validKey(key))
        return tl::make_unexpected(qtTrId("error.key"));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", scheme + " " + key.trimmed().toUtf8());
    auto *operation = new HttpRequester(
        network, request, QJsonDocument(data).toJson(QJsonDocument::Compact), parse, {});
    return std::unique_ptr<Requester>(operation);
}

CreatedRequest HttpRequester::get(QNetworkAccessManager &network, const QUrl &url, Parser parse,
                                  const QString &notFound)
{
    return std::unique_ptr<Requester>(new HttpRequester(network, QNetworkRequest(url), {}, parse, notFound));
}

HttpRequester::HttpRequester(QNetworkAccessManager &network, QNetworkRequest request, QByteArray body,
                             Parser parse, QString notFound)
    : network(network), request(std::move(request)), body(std::move(body)),
      parse(std::move(parse)), notFound(std::move(notFound))
{
}

HttpRequester::~HttpRequester()
{
    if (pending) {
        trace.finish(*pending, pending->bytesAvailable(), "cancelled");
        pending->disconnect(this);
        pending->abort();
        pending->deleteLater();
    }
}

void HttpRequester::start()
{
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setRawHeader("User-Agent", "Underlined/0.1");
    trace.start(traceId, 1, body.isEmpty() ? "GET" : "POST", body.size());
    pending = body.isEmpty() ? network.get(request) : network.post(request, body);
    QTimer::singleShot(45000, pending, &QNetworkReply::abort);
    connect(pending, &QIODevice::readyRead, this, [this] { trace.firstByte(); }, Qt::SingleShotConnection);
    connect(pending, &QNetworkReply::finished, this, [this] {
        auto *reply = std::exchange(pending, nullptr);
        reply->deleteLater();
        const auto bytes = reply->isReadable() ? reply->readAll() : QByteArray{};
        if (!bytes.isEmpty())
            trace.firstByte();
        metrics.sent = body.size();
        metrics.received = bytes.size();
        metrics.httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        metrics.networkError = reply->error();
        const auto document = QJsonDocument::fromJson(bytes);
        const auto failure = error(reply, notFound);
        if (!failure.message.isEmpty()) {
            metrics.failureReason = failure.reason;
            trace.finish(*reply, bytes.size(), "failed", metrics.failureReason);
            return emit finished(tl::make_unexpected(failure.message), failure.retryable);
        }
        auto result = parse(document);
        if (!result)
            metrics.failureReason = document.isNull() ? "invalid_json" : "invalid_response";
        trace.finish(*reply, bytes.size(), result ? "completed" : "failed", metrics.failureReason);
        emit finished(std::move(result));
    });
}

HttpRequester::Failure HttpRequester::error(QNetworkReply *reply, const QString &notFound)
{
    const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (code == 401 || code == 403)
        return {qtTrId("error.auth"), false, "authorization_failed"};
    if (code == 429 || code == 456)
        return {qtTrId("error.quota"), false, "quota_exceeded"};
    if (code == 404 && !notFound.isEmpty())
        return {notFound, false, "not_found"};
    if (code == 408 || reply->error() == QNetworkReply::OperationCanceledError ||
        reply->error() == QNetworkReply::TimeoutError)
        return {qtTrId("error.timeout"), true, "timeout"};
    if (code >= 500 && code < 600)
        return {qtTrId("error.server").arg(code), true, "server_error"};
    if (code && code != 200)
        return {qtTrId("error.http").arg(code), false, "unexpected_status"};
    if (!code || reply->error() != QNetworkReply::NoError)
        return {qtTrId("error.network"), true, "network_error"};
    return {};
}
