#include "authflow.h"
#include "accounthttp.h"
#include "core/log.h"
#include "services/credential.h"
#include <QDateTime>
#include <QMetaEnum>
#include <QPointer>
#include <QTimer>
#include <utility>

namespace ChatGpt {
namespace {
bool granted(const QJsonObject &tokens, const QString &scope)
{
    return tokens["scope"].toString().split(' ').contains(scope);
}
}

AuthFlow::AuthFlow(AccountHttp &http, Profiles &profiles) : http(http), profiles(profiles)
{
}

AuthFlow::~AuthFlow()
{
    // Closing the app while revocation is pending must not restore a signed-out session.
    if (stage == Revoking)
        discardTokens(true);
    profiles.end();
}

bool AuthFlow::enabled() const
{
    const auto saved = tokens();
    return usableCredential(saved["access_token"].toString()) && !profile()["sub"].toString().isEmpty()
        && granted(saved, planScope) && granted(saved, "resource.invoke");
}

QString AuthFlow::problem() const
{
    if (stage == Revoking || !signedIn())
        return qtTrId("chatgpt.signInRequired");
    if (!enabled())
        return qtTrId("chatgpt.permission");
    return {};
}

const char *AuthFlow::stageName() const
{
    return QMetaEnum::fromType<Stage>().valueToKey(stage);
}

void AuthFlow::prepare()
{
    if (prepared || stage != Idle)
        return;
    if (!profiles.begin())
        return finish(qtTrId("chatgpt.storage"));
    current = profiles.data["active"].toString();
    profiles.end();
    prepared = true;
    Log::write(Log::Debug, "chatgpt.prepared", {{"inference_enabled", enabled()}});
    if (enabled())
        emit authenticated();
    else
        emit changed(profile()["revocationUnconfirmed"].toBool() ? qtTrId("chatgpt.localOnly") : QString{});
}

void AuthFlow::finish(QString error)
{
    if (stage == Authorizing && error.isEmpty()) {
        Log::write(Log::Info, "chatgpt.sign_in_cancelled");
    } else {
        const auto level = stage == Exchanging || stage == Revoking ? Log::Info : Log::Debug;
        Log::write(error.isEmpty() ? level : Log::Warning, "chatgpt.operation_finished",
                   {{"stage", stageName()}, {"success", error.isEmpty()}});
    }
    const bool wasRefreshing = refreshing();
    profiles.end();
    stage = Idle;
    retryBrowser = {};
    emit changed(error);
    if (wasRefreshing) {
        if (error.isEmpty() && enabled())
            emit refreshed(tokens()["access_token"].toString());
        else
            emit refreshed(tl::make_unexpected(error.isEmpty() ? problem() : error));
    }
}

void AuthFlow::signIn(int account, bool consent, Browser open)
{
    if (stage != Idle)
        return;
    const auto ids = profiles.data["accounts"].toObject().keys();
    if (account < -1 || account >= ids.size())
        return;
    const auto selected = ids.value(account);
    if (!profiles.begin() || !profiles.save())
        return finish(qtTrId("chatgpt.storage"));
    prepared = true;
    retryBrowser = open;
    authorize(selected, consent, open);
}

void AuthFlow::authorize(const QString &selected, bool consent, const Browser &open)
{
    Log::write(Log::Info, "chatgpt.sign_in_started", {{"new_registration", selected.isEmpty()}});
    stage = Authorizing;
    authorization = new Authorization(this);
    connect(authorization, &Authorization::returned, this, [this, selected](const QString &code, const QString &error) {
        auto *attempt = std::exchange(authorization, nullptr);
        attempt->deleteLater();
        if (!error.isEmpty())
            return finish(error);
        const auto id = attempt->client;
        if (selected.isEmpty()) {
            // Even an expired code must not cause a second dynamic registration.
            if (profiles.data["accounts"].toObject().contains(id))
                return finish(qtTrId("chatgpt.loginError"));
            profiles.put(id, {});
            if (!profiles.save())
                return finish(qtTrId("chatgpt.storage"));
        }
        stage = Exchanging;
        emit changed({});
        exchange(id, attempt->nonce, {{"grant_type", "authorization_code"}, {"client_id", id},
                 {"code", code}, {"code_verifier", attempt->verifier},
                 {"redirect_uri", attempt->redirect}, {"resource", resource}});
    });
    // A listener can cancel the attempt as soon as the waiting state is published.
    QPointer<Authorization> attempt(authorization);
    emit changed({});
    if (attempt)
        attempt->start(profiles.data["host"].toString(), selected, profiles.account(selected), consent, open);
}

void AuthFlow::cancel()
{
    if (!authorization)
        return;
    delete std::exchange(authorization, nullptr);
    finish();
}

void AuthFlow::exchange(const QString &id, const QString &nonce, const QMap<QString, QString> &fields)
{
    http.send(stageName(), request(QUrl(tokenUrl)), fields,
              [this, id, nonce](QNetworkReply *reply, const QJsonObject &body) {
        const bool refresh = refreshing();
        if (!http.success(reply)) {
            const auto code = http.errorCode(body);
            const QStringList terminal{"invalid_grant", "invalid_refresh_token", "token_expired",
                                       "refresh_token_expired", "refresh_token_invalidated", "refresh_token_reused"};
            if (refresh && terminal.contains(code)) {
                Log::write(Log::Warning, "chatgpt.refresh_rejected", {{"action", "sign_in_required"}});
                return finish(qtTrId(discardTokens() ? "chatgpt.signInRequired" : "chatgpt.storage"));
            }
            if (code == "invalid_grant") {
                if (retryBrowser)
                    return authorize(id, false, std::exchange(retryBrowser, {}));
                return finish(qtTrId("chatgpt.newCode"));
            }
            return finish(http.failure(reply, body).message);
        }
        const bool identityOnly = !refresh && !granted(body, planScope) && !body.contains("access_token");
        const bool needsRefreshToken = refresh || granted(body, "offline_access");
        if (!identityOnly && (!usableCredential(body["access_token"].toString()) || body["expires_in"].toInteger() <= 0
            || body["token_type"].toString().compare("Bearer", Qt::CaseInsensitive) != 0
            || (needsRefreshToken && !usableCredential(body["refresh_token"].toString()))))
            return finish(qtTrId("chatgpt.loginError"));

        auto fresh = body;
        fresh["saved_at"] = QDateTime::currentSecsSinceEpoch();
        if (refresh && !fresh.contains("scope"))
            fresh["scope"] = tokens()["scope"];
        if (refresh && !fresh.contains("id_token")) {
            fresh["id_token"] = tokens()["id_token"];
            return storeTokens(id, fresh, {});
        }
        http.send(stageName(), request(QUrl("https://auth.openai.com/.well-known/jwks.json")), {},
                  [this, id, nonce, fresh](QNetworkReply *reply, const QJsonObject &keys) {
            if (!http.success(reply))
                return finish(http.failure(reply, keys).message);
            const auto claims = verifyIdentity(fresh["id_token"].toString(), keys, id, nonce);
            const auto subject = profiles.account(id)["sub"].toString();
            if (claims.isEmpty() || (!subject.isEmpty() && subject != claims["sub"].toString())) {
                Log::write(Log::Warning, "chatgpt.identity_rejected",
                           {{"reason", claims.isEmpty() ? "verification_failed" : "account_mismatch"}});
                return finish(qtTrId("chatgpt.identityError"));
            }
            storeTokens(id, fresh, claims);
        });
    });
}

void AuthFlow::storeTokens(const QString &id, QJsonObject fresh, const QJsonObject &claims)
{
    const bool login = stage == Exchanging;
    const auto previous = profiles.data;
    auto account = profiles.account(id);
    if (!claims.isEmpty()) {
        account["sub"] = claims["sub"];
        account["email"] = claims["email"].toString(account["email"].toString());
    }
    account.remove("revocationUnconfirmed");
    account["tokens"] = fresh;
    profiles.put(id, account);
    if (login)
        profiles.data["active"] = id;
    const bool welcomeUser = login && granted(fresh, planScope) && granted(fresh, "resource.invoke")
        && !profiles.data["welcomed"].toBool();
    if (welcomeUser)
        profiles.data["welcomed"] = true;
    if (!profiles.save()) {
        profiles.data = previous;
        return finish(qtTrId("chatgpt.storage"));
    }
    if (!login)
        return finish();
    current = id;
    emit accountChanged();
    finish();
    if (welcomeUser)
        emit welcome();
    if (enabled())
        emit authenticated();
}

void AuthFlow::access(QObject *context, Continue next)
{
    if (refreshing()) {
        Log::write(Log::Debug, "chatgpt.refresh_joined");
        connect(this, &AuthFlow::refreshed, context, next, Qt::SingleShotConnection);
        return;
    }
    if (stage != Idle)
        return next(tl::make_unexpected(qtTrId("chatgpt.busy")));
    if (!profiles.begin()) {
        const auto error = qtTrId("chatgpt.storage");
        finish(error);
        return next(tl::make_unexpected(error));
    }
    const auto saved = tokens();
    if (!enabled()) {
        profiles.end();
        return next(tl::make_unexpected(problem()));
    }
    const auto now = QDateTime::currentSecsSinceEpoch();
    const auto remaining = saved["expires_in"].toInteger() - (now - saved["saved_at"].toInteger());
    if (remaining > 60 || (remaining > 0 && (saved["earliest_refresh_at"].toInteger() > now
                                            || saved["refresh_token"].toString().isEmpty()))) {
        profiles.end();
        return next(saved["access_token"].toString());
    }
    if (saved["refresh_token"].toString().isEmpty()) {
        profiles.end();
        return next(tl::make_unexpected(qtTrId("chatgpt.signInRequired")));
    }
    stage = Refreshing;
    Log::write(Log::Debug, "chatgpt.refresh_started");
    connect(this, &AuthFlow::refreshed, context, next, Qt::SingleShotConnection);
    emit changed({});
    exchange(current, {}, {{"grant_type", "refresh_token"}, {"client_id", current},
                           {"refresh_token", saved["refresh_token"].toString()}, {"resource", resource}});
}

void AuthFlow::signOut()
{
    if (stage != Idle || current.isEmpty())
        return;
    if (!profiles.begin())
        return finish(qtTrId("chatgpt.storage"));
    stage = Revoking;
    Log::write(Log::Info, "chatgpt.sign_out_started");
    emit accountChanged();
    emit changed({});
    if (tokens()["refresh_token"].toString().isEmpty())
        return finish(discardTokens() ? QString{} : qtTrId("chatgpt.storage"));
    revoke(0);
}

void AuthFlow::revoke(int attempt)
{
    // Pin the endpoint published by https://auth.openai.com/.well-known/openid-configuration.
    http.send(stageName(), request(QUrl("https://auth.openai.com/api/accounts/oauth/revoke")),
              {{"token", tokens()["refresh_token"].toString()}, {"token_type_hint", "refresh_token"},
               {"client_id", current}}, [this, attempt](QNetworkReply *reply, const QJsonObject &) {
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (!http.success(reply) && attempt < 2 && (!status || status >= 500)) {
            Log::write(Log::Debug, "chatgpt.revoke_retry", {{"retry", attempt + 1}, {"delay_ms", 500 << attempt}});
            QTimer::singleShot(500 << attempt, this, [this, attempt] { revoke(attempt + 1); });
            return;
        }
        const bool confirmed = http.success(reply);
        if (!discardTokens(!confirmed))
            return finish(qtTrId("chatgpt.storage"));
        finish(confirmed ? QString{} : qtTrId("chatgpt.localOnly"));
    });
}

bool AuthFlow::discardTokens(bool unconfirmed)
{
    auto account = profile();
    account.remove("tokens");
    account["revocationUnconfirmed"] = unconfirmed;
    profiles.put(current, account);
    return profiles.save();
}
}
