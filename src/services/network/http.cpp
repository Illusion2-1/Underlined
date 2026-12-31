#include "http.h"
#include <QCoreApplication>
#include <QTimer>

namespace Http {
QNetworkReply *send(QNetworkAccessManager &network, QNetworkRequest request, Policy policy,
                    const QByteArray &body)
{
    // Never forward a credential or request body to a redirected endpoint.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    if (policy.identifyClient)
        request.setRawHeader("User-Agent", "Underlined/" + QCoreApplication::applicationVersion().toLatin1());
    if (policy.idleMs)
        request.setTransferTimeout(policy.idleMs);
    if (!body.isEmpty() && !request.header(QNetworkRequest::ContentTypeHeader).isValid())
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    auto *reply = body.isEmpty() ? network.get(request) : network.post(request, body);
    if (policy.deadlineMs)
        QTimer::singleShot(policy.deadlineMs, reply, &QNetworkReply::abort);
    return reply;
}
}
