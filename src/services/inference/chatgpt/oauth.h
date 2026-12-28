#pragma once

#include "core/ports/chatgptaccount.h"
#include <QJsonObject>
#include <QNetworkRequest>
#include <QTcpServer>

namespace ChatGpt {
inline constexpr auto issuer = "https://auth.openai.com";
inline constexpr auto resource = "https://api.openai.com/v1";
inline constexpr auto tokenUrl = "https://auth.openai.com/api/accounts/oauth/token";
inline constexpr auto planScope = "chatgpt.tokens.use.direct";

QNetworkRequest request(const QUrl &url, const QString &token = {});
QByteArray form(const QMap<QString, QString> &fields);
QJsonObject verifyIdentity(const QString &jwt, const QJsonObject &jwks, const QString &clientId,
                           const QString &nonce);

class Authorization final : public QObject
{
    Q_OBJECT
public:
    explicit Authorization(QObject *parent);
    void start(const QString &hostId, const QString &clientId, const QJsonObject &profile,
               bool consent, const ChatGptAccount::Browser &open);
    QString nonce;
    QString verifier;
    QString redirect;
    QString client;

signals:
    void returned(QString code, QString error);

private:
    void accept();
    void complete(const QString &code, const QString &error);
    QTcpServer server;
    QString state;
    bool done = false;
};
}
