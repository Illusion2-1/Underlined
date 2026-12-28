#pragma once

#include "oauth.h"
#include "profiles.h"
#include "core/domain/types.h"
#include "services/network/httprequester.h"
#include <QPointer>

namespace ChatGpt {
class Client final : public ChatGptAccount
{
    Q_OBJECT
public:
    Client(QNetworkAccessManager &network, const QString &directory);
    ~Client() override;
    QVariantMap state() const override;
    void prepare() override;
    void signIn(int account, bool consent, Browser open) override;
    void cancel() override;
    void signOut() override;
    void loadModels() override;
    void chooseModel(const QString &slug) override;

    using Continue = std::function<void(TextResult)>;
    void access(QObject *context, Continue next);
    QString model() const;
    QString problem() const;
    HttpRequester::Failure failure(QNetworkReply *reply, const QJsonObject &body);

signals:
    void refreshed(TextResult result);

private:
    enum Stage { Idle, Authorizing, Exchanging, Refreshing, Listing, Revoking };
    Q_ENUM(Stage)
    using Handler = std::function<void(QNetworkReply *, const QJsonObject &)>;
    void send(const QNetworkRequest &req, const QMap<QString, QString> &fields, Handler handler);
    void authorize(const QString &id, bool consent, const Browser &open);
    void exchange(const QString &id, const QString &nonce, const QMap<QString, QString> &fields);
    void storeTokens(const QString &id, QJsonObject tokens, const QJsonObject &claims);
    void revoke(int attempt);
    bool discardTokens(bool unconfirmed = false);
    void finish(QString error = {});
    bool enabled() const;
    QJsonObject profile() const { return profiles.account(current); }
    QJsonObject tokens() const { return profile()["tokens"].toObject(); }

    QNetworkAccessManager &network;
    Profiles profiles;
    Stage stage = Idle;
    Authorization *auth = nullptr;
    Browser retryBrowser;
    QPointer<QNetworkReply> pending;
    QString current;
    QString message;
    QVariantList models;
    bool prepared = false;
    bool limited = false;
};
}
