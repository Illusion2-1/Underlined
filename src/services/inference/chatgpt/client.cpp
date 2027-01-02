#include "client.h"
#include "../models.h"
#include "core/log.h"
#include <QJsonArray>
#include <utility>

namespace ChatGpt {
Client::Client(QNetworkAccessManager &network, const QString &directory)
    : profiles(directory), http(network), auth(http, profiles)
{
    connect(&auth, &AuthFlow::authenticated, this, &Client::loadModels);
    connect(&auth, &AuthFlow::welcome, this, &Client::welcome);
    connect(&auth, &AuthFlow::accountChanged, this, [this] {
        models.clear();
        limited = false;
        emit accountChanged();
    });
    connect(&auth, &AuthFlow::changed, this, [this](const QString &error) {
        if (!auth.signedIn())
            models.clear();
        message = error;
        emit changed();
    });
    connect(&http, &AccountHttp::usageLimited, this, [this] {
        limited = true;
        emit changed();
    });
}

bool Client::hasModel(const QString &slug) const
{
    return !limits(slug).id.isEmpty();
}

ModelInfo Client::limits(const QString &slug) const
{
    for (const auto &item : models)
        if (item.id == slug)
            return item;
    return {};
}

QString Client::model() const
{
    const auto selected = profiles.account(auth.accountId())["model"].toString();
    return hasModel(selected) ? selected : models.value(0).id;
}

QString Client::problem() const
{
    const auto error = auth.problem();
    if (!error.isEmpty())
        return error;
    if (limited)
        return qtTrId("chatgpt.limit");
    if (models.isEmpty())
        return message.isEmpty() ? qtTrId("chatgpt.modelsError") : message;
    return {};
}

QVariantMap Client::state() const
{
    QVariantList choices;
    for (const auto &item : models)
        choices.append(item.fields());
    QStringList labels;
    const auto ids = profiles.data["accounts"].toObject().keys();
    for (const auto &id : ids) {
        const auto email = profiles.account(id)["email"].toString();
        labels << (email.isEmpty() ? "ChatGPT" : email) + "  ·  " + id.right(8);
    }
    return {{"accounts", labels}, {"active", ids.indexOf(auth.accountId())}, {"models", choices},
            {"signedIn", auth.signedIn()}, {"enabled", auth.enabled()}, {"model", model()},
            {"ready", problem().isEmpty()}, {"limited", limited}, {"busy", busy()},
            {"waiting", auth.waiting()}, {"error", message}};
}

void Client::signIn(int account, bool consent, Browser open)
{
    if (!listing)
        auth.signIn(account, consent, std::move(open));
}

void Client::access(QObject *context, AuthFlow::Continue next)
{
    if (listing && !auth.refreshing())
        return next(tl::make_unexpected(qtTrId("chatgpt.busy")));
    if (limited)
        return next(tl::make_unexpected(qtTrId("chatgpt.limit")));
    auth.access(context, std::move(next));
}

void Client::loadModels()
{
    if (busy() || !auth.enabled())
        return;
    // Reserve the listing across token refresh. Other requests may join that refresh.
    listing = true;
    limited = false;
    auth.access(this, [this](TextResult token) {
        if (!token)
            return finishListing(token.error());
        message.clear();
        emit changed();
        http.send("Listing", request(QUrl("https://api.openai.com/v1/models"), *token), {},
                  [this](QNetworkReply *reply, const QJsonObject &body) {
            if (!http.success(reply))
                return finishListing(http.failure(reply, body).message);
            models.clear();
            for (const QJsonValue item : body["models"].toArray()) {
                const auto slug = item["slug"].toString();
                if (item["visibility"] == "list" && !slug.isEmpty())
                    models.append(Inference::modelInfo(item, slug, item["display_name"].toString()));
            }
            Log::write(Log::Debug, "chatgpt.models_loaded", {{"count", models.size()}});
            finishListing(models.isEmpty() ? qtTrId("chatgpt.modelsError") : QString{});
        });
    });
}

void Client::finishListing(const QString &error)
{
    listing = false;
    message = error;
    Log::write(error.isEmpty() ? Log::Debug : Log::Warning, "chatgpt.operation_finished",
               {{"stage", "Listing"}, {"success", error.isEmpty()}});
    emit changed();
}

void Client::chooseModel(const QString &slug)
{
    if (busy() || slug == model() || !hasModel(slug))
        return;
    bool saved = false;
    if (profiles.begin()) {
        const auto id = auth.accountId();
        const auto previous = profiles.account(id);
        auto updated = previous;
        updated["model"] = slug;
        profiles.put(id, updated);
        saved = profiles.save();
        if (!saved)
            profiles.put(id, previous);
    }
    profiles.end();
    message = saved ? QString{} : qtTrId("chatgpt.storage");
    emit changed();
}
}
