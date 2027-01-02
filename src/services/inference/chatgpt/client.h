#pragma once

#include "accounthttp.h"
#include "authflow.h"
#include "core/domain/modelinfo.h"

namespace ChatGpt {
class Client final : public ChatGptAccount
{
    Q_OBJECT
public:
    Client(QNetworkAccessManager &network, const QString &directory);
    QVariantMap state() const override;
    void prepare() override { if (!listing) auth.prepare(); }
    void signIn(int account, bool consent, Browser open) override;
    void cancel() override { auth.cancel(); }
    void signOut() override { if (!listing) auth.signOut(); }
    void loadModels() override;
    void chooseModel(const QString &slug) override;

    void access(QObject *context, AuthFlow::Continue next);
    bool hasModel(const QString &slug) const;
    QString model() const;
    ModelInfo limits(const QString &slug) const;
    QString problem() const;
    HttpRequester::Failure failure(QNetworkReply *reply, const QJsonObject &body) { return http.failure(reply, body); }

private:
    bool busy() const { return listing || auth.busy(); }
    void finishListing(const QString &error);

    Profiles profiles;
    AccountHttp http;
    AuthFlow auth;
    QString message;
    QList<ModelInfo> models;
    bool listing = false;
    bool limited = false;
};
}
