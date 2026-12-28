#include "client.h"
#include "core/log.h"
#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QMetaEnum>
#include <QTimer>
#include <utility>

namespace ChatGpt {
namespace {
bool success(QNetworkReply *reply)
{
    return reply->error() == QNetworkReply::NoError &&
           reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
}

bool granted(const QJsonObject &tokens, const QString &scope)
{
    return tokens["scope"].toString().split(' ').contains(scope);
}

QString errorCode(const QJsonObject &body)
{
    const auto error = body["error"];
    return error.isString() ? error.toString() : error["code"].toString(body["code"].toString());
}

bool usable(const QString &token)
{
    return !token.trimmed().isEmpty() && !token.contains('\r') && !token.contains('\n');
}
}

Client::Client(QNetworkAccessManager &network, const QString &directory)
    : network(network), profiles(directory)
{
}

Client::~Client()
{
    // Closing the app while revocation is pending must not restore a signed-out session.
    if (stage == Revoking)
        discardTokens(true);
    if (pending) {
        pending->disconnect(this);
        pending->abort();
        pending->deleteLater();
    }
}

bool Client::enabled() const
{
    const auto saved = tokens();
    return usable(saved["access_token"].toString()) && !profile()["sub"].toString().isEmpty()
        && granted(saved, planScope) && granted(saved, "resource.invoke");
}

QString Client::model() const
{
    const auto selected = profile()["model"].toString();
    for (const auto &item : models)
        if (item.toMap()["id"] == selected)
            return selected;
    return models.value(0).toMap()["id"].toString();
}

QString Client::problem() const
{
    if (stage == Revoking || tokens().isEmpty())
        return qtTrId("chatgpt.signInRequired");
    if (!enabled())
        return qtTrId("chatgpt.permission");
    if (limited)
        return qtTrId("chatgpt.limit");
    if (models.isEmpty())
        return message.isEmpty() ? qtTrId("chatgpt.modelsError") : message;
    return {};
}

QVariantMap Client::state() const
{
    QStringList labels;
    const auto ids = profiles.data["accounts"].toObject().keys();
    for (const auto &id : ids) {
        const auto email = profiles.account(id)["email"].toString();
        labels << (email.isEmpty() ? "ChatGPT" : email) + "  ·  " + id.right(8);
    }
    return {{"accounts", labels}, {"active", ids.indexOf(current)}, {"models", models},
            {"signedIn", !tokens().isEmpty()}, {"enabled", enabled()}, {"model", model()},
            {"ready", problem().isEmpty()}, {"limited", limited}, {"busy", stage != Idle},
            {"waiting", stage == Authorizing}, {"error", message}};
}

void Client::prepare()
{
    if (prepared || stage != Idle)
        return;
    if (!profiles.begin())
        return finish(qtTrId("chatgpt.storage"));
    current = profiles.data["active"].toString();
    if (profile()["revocationUnconfirmed"].toBool())
        message = qtTrId("chatgpt.localOnly");
    profiles.end();
    prepared = true;
    Log::write(Log::Debug, "chatgpt.prepared", {{"inference_enabled", enabled()}});
    if (enabled())
        loadModels();
    else
        emit changed();
}

void Client::finish(QString error)
{
    if (stage == Authorizing && error.isEmpty()) {
        Log::write(Log::Info, "chatgpt.sign_in_cancelled");
    } else {
        const auto level = stage == Exchanging || stage == Revoking ? Log::Info : Log::Debug;
        Log::write(error.isEmpty() ? level : Log::Warning, "chatgpt.operation_finished",
                   {{"stage", QMetaEnum::fromType<Stage>().valueToKey(stage)}, {"success", error.isEmpty()}});
    }
    const bool refreshing = stage == Refreshing;
    profiles.end();
    stage = Idle;
    retryBrowser = {};
    message = error;
    emit changed();
    if (refreshing) {
        if (error.isEmpty() && enabled())
            emit refreshed(tokens()["access_token"].toString());
        else
            emit refreshed(tl::make_unexpected(error.isEmpty() ? problem() : error));
    }
}

void Client::send(const QNetworkRequest &req, const QMap<QString, QString> &fields, Handler handler)
{
    auto r = req;
    if (!fields.isEmpty())
        r.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    const QJsonObject context{{"stage", QMetaEnum::fromType<Stage>().valueToKey(stage)},
                              {"method", fields.isEmpty() ? "GET" : "POST"}};
    Log::write(Log::Debug, "chatgpt.http_started", context);
    QElapsedTimer timer;
    timer.start();
    pending = fields.isEmpty() ? network.get(r) : network.post(r, form(fields));
    QTimer::singleShot(45000, pending, &QNetworkReply::abort);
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

void Client::signIn(int account, bool consent, Browser open)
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

void Client::authorize(const QString &selected, bool consent, const Browser &open)
{
    Log::write(Log::Info, "chatgpt.sign_in_started", {{"new_registration", selected.isEmpty()}});
    stage = Authorizing;
    message.clear();
    emit changed();
    auth = new Authorization(this);
    connect(auth, &Authorization::returned, this, [this, selected](const QString &code, const QString &error) {
        auto *attempt = auth;
        auth = nullptr;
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
        emit changed();
        exchange(id, attempt->nonce, {{"grant_type", "authorization_code"}, {"client_id", id},
                 {"code", code}, {"code_verifier", attempt->verifier},
                 {"redirect_uri", attempt->redirect}, {"resource", resource}});
    });
    auth->start(profiles.data["host"].toString(), selected, profiles.account(selected), consent, open);
}

void Client::cancel()
{
    if (!auth)
        return;
    auth->disconnect(this);
    delete auth;
    auth = nullptr;
    finish();
}

void Client::exchange(const QString &id, const QString &nonce, const QMap<QString, QString> &fields)
{
    send(request(QUrl(tokenUrl)), fields, [this, id, nonce](QNetworkReply *reply, const QJsonObject &body) {
        const bool refresh = stage == Refreshing;
        if (!success(reply)) {
            const auto code = errorCode(body);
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
            return finish(failure(reply, body).message);
        }
        const bool identityOnly = !refresh && !granted(body, planScope) && !body.contains("access_token");
        if (!identityOnly && (!usable(body["access_token"].toString()) || body["expires_in"].toInteger() <= 0
            || body["token_type"].toString().compare("Bearer", Qt::CaseInsensitive) != 0
            || ((refresh || granted(body, "offline_access")) && !usable(body["refresh_token"].toString()))))
            return finish(qtTrId("chatgpt.loginError"));

        auto fresh = body;
        fresh["saved_at"] = QDateTime::currentSecsSinceEpoch();
        if (refresh && !fresh.contains("scope"))
            fresh["scope"] = tokens()["scope"];
        if (refresh && !fresh.contains("id_token")) {
            fresh["id_token"] = tokens()["id_token"];
            return storeTokens(id, fresh, {});
        }
        send(request(QUrl("https://auth.openai.com/.well-known/jwks.json")), {},
             [this, id, nonce, fresh](QNetworkReply *reply, const QJsonObject &keys) {
            if (!success(reply))
                return finish(failure(reply, keys).message);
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

void Client::storeTokens(const QString &id, QJsonObject fresh, const QJsonObject &claims)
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
    models.clear();
    limited = false;
    emit accountChanged();
    finish();
    if (welcomeUser)
        emit welcome();
    if (enabled())
        loadModels();
}

void Client::access(QObject *context, Continue next)
{
    if (stage == Refreshing) {
        Log::write(Log::Debug, "chatgpt.refresh_joined");
        connect(this, &Client::refreshed, context, next, Qt::SingleShotConnection);
        return;
    }
    if (stage != Idle)
        return next(tl::make_unexpected(qtTrId("chatgpt.busy")));
    if (!profiles.begin()) {
        finish(qtTrId("chatgpt.storage"));
        return next(tl::make_unexpected(message));
    }
    const auto saved = tokens();
    if (!enabled() || limited) {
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
    connect(this, &Client::refreshed, context, next, Qt::SingleShotConnection);
    emit changed();
    exchange(current, {}, {{"grant_type", "refresh_token"}, {"client_id", current},
                           {"refresh_token", saved["refresh_token"].toString()}, {"resource", resource}});
}

void Client::loadModels()
{
    if (stage != Idle || !enabled())
        return;
    limited = false;
    access(this, [this](TextResult token) {
        if (!token)
            return finish(token.error());
        stage = Listing;
        message.clear();
        emit changed();
        send(request(QUrl("https://api.openai.com/v1/models"), *token), {},
             [this](QNetworkReply *reply, const QJsonObject &body) {
            if (!success(reply))
                return finish(failure(reply, body).message);
            models.clear();
            for (const QJsonValue item : body["models"].toArray()) {
                const auto slug = item["slug"].toString();
                if (item["visibility"] == "list" && !slug.isEmpty())
                    models.append(QVariantMap{{"id", slug}, {"label", item["display_name"].toString(slug)}});
            }
            Log::write(Log::Debug, "chatgpt.models_loaded", {{"count", models.size()}});
            finish(models.isEmpty() ? qtTrId("chatgpt.modelsError") : QString{});
        });
    });
}

void Client::chooseModel(const QString &slug)
{
    if (stage != Idle || slug == model())
        return;
    for (const auto &item : models) {
        if (item.toMap()["id"] != slug)
            continue;
        if (!profiles.begin())
            return finish(qtTrId("chatgpt.storage"));
        auto updated = profile();
        updated["model"] = slug;
        profiles.put(current, updated);
        return finish(profiles.save() ? QString{} : qtTrId("chatgpt.storage"));
    }
}

void Client::signOut()
{
    if (stage != Idle || current.isEmpty())
        return;
    if (!profiles.begin())
        return finish(qtTrId("chatgpt.storage"));
    stage = Revoking;
    Log::write(Log::Info, "chatgpt.sign_out_started");
    models.clear();
    limited = false;
    emit accountChanged();
    emit changed();
    if (tokens()["refresh_token"].toString().isEmpty())
        return finish(discardTokens() ? QString{} : qtTrId("chatgpt.storage"));
    revoke(0);
}

void Client::revoke(int attempt)
{
    // Pin the endpoint published by https://auth.openai.com/.well-known/openid-configuration.
    send(request(QUrl("https://auth.openai.com/api/accounts/oauth/revoke")),
         {{"token", tokens()["refresh_token"].toString()}, {"token_type_hint", "refresh_token"},
          {"client_id", current}}, [this, attempt](QNetworkReply *reply, const QJsonObject &) {
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (!success(reply) && attempt < 2 && (!status || status >= 500)) {
            Log::write(Log::Debug, "chatgpt.revoke_retry", {{"retry", attempt + 1}, {"delay_ms", 500 << attempt}});
            QTimer::singleShot(500 << attempt, this, [this, attempt] { revoke(attempt + 1); });
            return;
        }
        const bool confirmed = success(reply);
        if (!discardTokens(!confirmed))
            return finish(qtTrId("chatgpt.storage"));
        finish(confirmed ? QString{} : qtTrId("chatgpt.localOnly"));
    });
}

bool Client::discardTokens(bool unconfirmed)
{
    auto account = profile();
    account.remove("tokens");
    account["revocationUnconfirmed"] = unconfirmed;
    profiles.put(current, account);
    models.clear();
    return profiles.save();
}

HttpRequester::Failure Client::failure(QNetworkReply *reply, const QJsonObject &body)
{
    const auto code = errorCode(body);
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    HttpRequester::Failure result;
    if (code == "subscription_sharing_usage_limit_exceeded") {
        limited = true;
        emit changed();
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
