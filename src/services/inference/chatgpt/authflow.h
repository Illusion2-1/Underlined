#pragma once

#include "oauth.h"
#include "profiles.h"
#include "core/domain/types.h"

namespace ChatGpt {
class AccountHttp;

class AuthFlow final : public QObject
{
    Q_OBJECT
public:
    using Browser = ChatGptAccount::Browser;
    using Continue = std::function<void(TextResult)>;
    AuthFlow(AccountHttp &http, Profiles &profiles);
    ~AuthFlow() override;
    void prepare();
    void signIn(int account, bool consent, Browser open);
    void cancel();
    void signOut();
    void access(QObject *context, Continue next);
    bool busy() const { return stage != Idle; }
    bool refreshing() const { return stage == Refreshing; }
    bool waiting() const { return stage == Authorizing; }
    bool signedIn() const { return !tokens().isEmpty(); }
    bool enabled() const;
    QString problem() const;
    QString accountId() const { return current; }

signals:
    void changed(QString error);
    void accountChanged();
    void authenticated();
    void welcome();
    void refreshed(TextResult result);

private:
    enum Stage { Idle, Authorizing, Exchanging, Refreshing, Revoking };
    Q_ENUM(Stage)
    const char *stageName() const;
    void authorize(const QString &id, bool consent, const Browser &open);
    void exchange(const QString &id, const QString &nonce, const QMap<QString, QString> &fields);
    void storeTokens(const QString &id, QJsonObject tokens, const QJsonObject &claims);
    void revoke(int attempt);
    bool discardTokens(bool unconfirmed = false);
    void finish(QString error = {});
    QJsonObject profile() const { return profiles.account(current); }
    QJsonObject tokens() const { return profile()["tokens"].toObject(); }

    AccountHttp &http;
    Profiles &profiles;
    Stage stage = Idle;
    Authorization *authorization = nullptr;
    Browser retryBrowser;
    QString current;
    bool prepared = false;
};
}
