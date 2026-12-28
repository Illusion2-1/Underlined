#include "networktrace.h"
#include "core/log.h"
#include <QNetworkReply>

void NetworkTrace::start(qint64 trace, int turn, const char *method, qint64 sent, QJsonObject details)
{
    fields = {{"trace", trace}, {"turn", turn}, {"method", method}, {"sent_bytes", sent}};
    firstByteMs = -1;
    timer.start();
    Log::write(Log::Info, "network.started", context(details));
}

QJsonObject NetworkTrace::context(QJsonObject details) const
{
    for (auto it = fields.constBegin(); it != fields.constEnd(); ++it)
        details.insert(it.key(), it.value());
    details["elapsed_ms"] = timer.elapsed();
    return details;
}

void NetworkTrace::firstByte()
{
    if (firstByteMs >= 0)
        return;
    firstByteMs = timer.elapsed();
    Log::write(Log::Debug, "network.first_byte", context());
}

void NetworkTrace::finish(const QNetworkReply &reply, qint64 received, const char *outcome,
                          const char *reason, QJsonObject details) const
{
    auto result = context(details);
    result["outcome"] = outcome;
    result["received_bytes"] = received;
    result["http_status"] = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    result["network_error"] = int(reply.error());
    if (firstByteMs >= 0)
        result["first_byte_ms"] = firstByteMs;
    if (reason)
        result["reason"] = reason;
    Log::write(reason ? Log::Warning : Log::Info, "network.finished", result);
}
