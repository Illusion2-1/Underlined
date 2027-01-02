#include "models.h"
#include "services/credential.h"
#include "services/network/http.h"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>

namespace Inference {
namespace {
int positive(std::initializer_list<QJsonValue> values)
{
    for (const auto &value : values)
        if (value.toInt() > 0)
            return value.toInt();
    return 0;
}

QByteArray fingerprint(const QString &key)
{
    return QCryptographicHash::hash(key.trimmed().toUtf8(), QCryptographicHash::Sha256);
}
}

ModelInfo modelInfo(const QJsonValue &item, const QString &id, const QString &label)
{
    const auto top = item["top_provider"];
    return {id, label.isEmpty() ? id : label,
            positive({item["inputTokenLimit"], item["max_input_tokens"], item["input_token_limit"]}),
            positive({item["outputTokenLimit"], item["max_output_tokens"], item["output_token_limit"],
                      top["max_completion_tokens"], item["max_completion_tokens"]}),
            positive({top["context_length"], item["context_length"], item["context_window"]})};
}

Models::~Models()
{
    cancel();
}

void Models::cancel()
{
    if (pending) {
        pending->disconnect(this);
        pending->abort();
        pending->deleteLater();
        pending = nullptr;
    }
}

ModelInfo Models::find(const QUrl &baseUrl, const QString &key, const QString &id) const
{
    if (endpoint != baseUrl || credential != fingerprint(key))
        return {};
    for (const auto &model : models)
        if (model.id == id || (provider == Gemini && "models/" + model.id == id))
            return model;
    return {};
}

QVariantMap Models::state() const
{
    QVariantList items;
    for (const auto &model : models)
        items.append(model.fields());
    return {{"models", items}, {"loading", bool(pending)}, {"failed", failed}, {"endpoint", endpoint.toString()}};
}

void Models::load(const QUrl &baseUrl, const QString &key, bool refresh)
{
    const bool available = baseUrl.isValid() && usableCredential(key);
    const auto url = available ? baseUrl : QUrl{};
    const auto identity = available ? fingerprint(key) : QByteArray{};
    if (endpoint == url && credential == identity) {
        if (!refresh || pending)
            return;
    } else {
        cancel();
        endpoint = url;
        credential = identity;
        models.clear();
    }
    failed = false;
    pages.clear();
    seen.clear();
    cursors.clear();
    if (available) {
        QNetworkRequest request(endpoint.resolved(QUrl("models")));
        if (provider == Gemini)
            request.setRawHeader("x-goog-api-key", key.trimmed().toUtf8());
        else
            request.setRawHeader("Authorization", "Bearer " + key.trimmed().toUtf8());
        fetch(request);
    }
    emit changed();
}

void Models::fetch(QNetworkRequest request)
{
    pending = Http::send(network, request, Http::quota);
    connect(pending, &QNetworkReply::finished, this, [this, request] {
        auto *reply = pending.data();
        pending = nullptr;
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError
            || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
            failed = true;
            return emit changed();
        }
        const auto body = QJsonDocument::fromJson(reply->readAll()).object();
        const bool gemini = provider == Gemini;
        const auto items = body[gemini ? "models" : "data"].toArray();
        for (const QJsonValue item : items) {
            auto id = item[gemini ? "name" : "id"].toString().trimmed();
            if (gemini) {
                const auto methods = item["supportedGenerationMethods"];
                if (methods.isArray() && !methods.toArray().contains("generateContent"))
                    continue;
                if (id.startsWith("models/"))
                    id.remove(0, 7);
            }
            if (id.isEmpty() || seen.contains(id))
                continue;
            seen.insert(id);
            pages.append(modelInfo(item, id, gemini ? item["displayName"].toString() : id));
        }
        const auto next = gemini ? body["nextPageToken"].toString()
                                 : body["has_more"].toBool() ? body["last_id"].toString() : QString{};
        if (!next.isEmpty() && !cursors.contains(next) && cursors.size() < 100) {
            cursors.insert(next);
            auto url = request.url();
            QUrlQuery query;
            query.addQueryItem(gemini ? "pageToken" : "after", next);
            url.setQuery(query);
            auto page = request;
            page.setUrl(url);
            return fetch(page);
        }
        failed = pages.isEmpty() || !next.isEmpty() || !body[gemini ? "models" : "data"].isArray();
        if (!failed)
            models = std::move(pages);
        emit changed();
    });
}
}
