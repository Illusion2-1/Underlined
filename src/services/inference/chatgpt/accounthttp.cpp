#include "accounthttp.h"
#include "oauth.h"
#include "core/log.h"
#include "services/network/http.h"
#include <QElapsedTimer>

namespace ChatGpt {
AccountHttp::~AccountHttp()
{
    if (pending) {
        pending->disconnect(this);
        pending->abort();
        pending->deleteLater();
    }
}

bool AccountHttp::success(QNetworkReply *reply)
{
    return reply->error() == QNetworkReply::NoError &&
           reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
}

QString AccountHttp::errorCode(const QJsonObject &body)
{
    const auto error = body["error"];
    return error.isString() ? error.toString() : error["code"].toString(body["code"].toString());
}

void AccountHttp::send(const char *stage, QNetworkRequest request, const QMap<QString, QString> &fields, Handler handler)
{
    Q_ASSERT(!pending);
    if (!fields.isEmpty())
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    const QJsonObject context{{"stage", stage}, {"method", fields.isEmpty() ? "GET" : "POST"}};
    Log::write(Log::Debug, "chatgpt.http_started", context);
    QElapsedTimer timer;
    timer.start();
    pending = Http::send(network, request, Http::account, form(fields));
    connect(pending, &QNetworkReply::finished, this, [this, handler, context, timer] {
        auto *reply = pending.data();
        pending = nullptr;
        reply->deleteLater();
        auto fields = context;
        fields["http_status"] = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        fields["network_error"] = int(reply->error());
        fields["elapsed_ms"] = timer.elapsed();
        Log::write(success(reply) ? Log::Debug : Log::Warning, "chatgpt.http_finished", fields);
        const auto bytes = reply->isReadable() ? reply->readAll() : QByteArray{};
        handler(reply, QJsonDocument::fromJson(bytes).object());
    });
}

HttpRequester::Failure AccountHttp::failure(QNetworkReply *reply, const QJsonObject &body)
{
    const auto code = errorCode(body);
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    HttpRequester::Failure result;
    if (code == "subscription_sharing_usage_limit_exceeded") {
        emit usageLimited();
        result = {qtTrId("chatgpt.limit"), false, "usage_limit"};
    } else if (code == "subscription_sharing_user_not_eligible") {
        result = {qtTrId("chatgpt.ineligible"), false, "ineligible"};
    } else if (code == "subscription_sharing_usage_unavailable" || code == "subscription_sharing_user_unavailable"
               || status >= 500) {
        result = {qtTrId("chatgpt.unavailable"), true, "unavailable"};
    } else if (status == 401 || status == 403) {
        result = {qtTrId("chatgpt.unauthorized"), false, "authorization_failed"};
    } else if (code == "subscription_sharing_unsupported_capability") {
        result = {qtTrId("chatgpt.unsupported"), false, "unsupported_capability"};
    } else {
        result = HttpRequester::error(reply);
        if (result.message.isEmpty())
            result = {qtTrId("error.incomplete"), false, "incomplete_response"};
    }
    QStringList details;
    if (status >= 300)
        details << QString("HTTP %1").arg(status);
    for (const auto &detail : {code, body["error"]["param"].toString(), QString::fromLatin1(reply->rawHeader("x-request-id"))})
        if (!detail.isEmpty())
            details << detail.left(128);
    if (!details.isEmpty())
        result.message += " (" + details.join(", ") + ")";
    return result;
}
}
