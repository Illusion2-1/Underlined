#pragma once

#include "services/network/httprequester.h"
#include <QPointer>

namespace ChatGpt {
// Account operations are serialized. Inference uses its own streaming transport.
class AccountHttp final : public QObject
{
    Q_OBJECT
public:
    explicit AccountHttp(QNetworkAccessManager &network) : network(network) {}
    ~AccountHttp() override;
    using Handler = std::function<void(QNetworkReply *, const QJsonObject &)>;
    void send(const char *stage, QNetworkRequest request, const QMap<QString, QString> &fields, Handler handler);
    static bool success(QNetworkReply *reply);
    static QString errorCode(const QJsonObject &body);
    HttpRequester::Failure failure(QNetworkReply *reply, const QJsonObject &body);

signals:
    void usageLimited();

private:
    QNetworkAccessManager &network;
    QPointer<QNetworkReply> pending;
};
}
