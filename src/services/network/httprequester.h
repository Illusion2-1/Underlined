#pragma once

#include "core/ports/requestfactory.h"
#include "networktrace.h"
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <functional>

class HttpRequester final : public Requester
{
public:
    using Parser = std::function<LookupResult(const QJsonDocument &)>;
    struct Failure {
        QString message;
        bool retryable = false;
        const char *reason = nullptr;
    };
    static Failure error(QNetworkReply *reply, const QString &notFound = {});
    static bool validKey(const QString &key);
    static CreatedRequest postJson(QNetworkAccessManager &network, const QUrl &url,
                                   const QByteArray &scheme, const QString &key,
                                   const QJsonObject &data, Parser parse);
    static CreatedRequest get(QNetworkAccessManager &network, const QUrl &url, Parser parse,
                              const QString &notFound = {});
    ~HttpRequester() override;
    void start() override;

private:
    HttpRequester(QNetworkAccessManager &network, QNetworkRequest request, QByteArray body,
                  Parser parse, QString notFound);

    QNetworkAccessManager &network;
    QNetworkRequest request;
    QByteArray body;
    Parser parse;
    QString notFound;
    QNetworkReply *pending = nullptr;
    NetworkTrace trace;
};
