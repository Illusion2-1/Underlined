#include "historylookup.h"
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSet>
#include <QTimer>
#include <QtConcurrentRun>
#include <cmath>
#include <numeric>

namespace Inference {
namespace {
using HistoryRanking::excerpt;
using HistoryRanking::resultLimit;

QString document(const HistoryEntry &row, const QString &query)
{
    return excerpt(row.source, query) + '\n' + excerpt(row.translation, query);
}
}

HistoryLookup::HistoryLookup(QNetworkAccessManager &network, const InferenceInput &input, RequestUsage &usage)
    : network(network), reader(input.history), language(input.language), baseUrl(input.baseUrl),
      key(input.apiKey), embeddingModel(input.embeddingModel), rerankModel(input.rerankModel), usage(usage)
{
}

HistoryLookup::~HistoryLookup()
{
    if (pending) {
        pending->disconnect(this);
        pending->abort();
        pending->deleteLater();
    }
}

void HistoryLookup::start(const HistorySearch &search, std::function<void(HistoryReport)> callback)
{
    query = search.query;
    semantic = search.remote;
    done = std::move(callback);
    auto *worker = new QFutureWatcher<HistoryRanking::Matches>(this);
    connect(worker, &QFutureWatcherBase::finished, this, [this, worker] {
        const auto matches = worker->result();
        worker->deleteLater();
        fallback = matches.local;
        candidates = matches.shortlist;
        if (semantic && !candidates.isEmpty())
            embed();
        else
            finish(fallback);
    });
    // Keep SQLite on its owning thread. Only immutable values enter the worker.
    worker->setFuture(QtConcurrent::run(HistoryRanking::match, reader->entries(language), query));
}

void HistoryLookup::post(const QString &route, const QJsonObject &body, std::function<void(QJsonObject)> receive)
{
    QNetworkRequest request(baseUrl.resolved(QUrl(route)));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", "Bearer " + key.trimmed().toUtf8());
    const auto bytes = QJsonDocument(body).toJson(QJsonDocument::Compact);
    ++usage.requests;
    usage.sent += bytes.size();
    pending = network.post(request, bytes);
    QTimer::singleShot(15000, pending, &QNetworkReply::abort);
    connect(pending, &QNetworkReply::finished, this, [this, receive] {
        auto *reply = pending.data();
        pending = nullptr;
        reply->deleteLater();
        const auto data = reply->isReadable() ? reply->readAll() : QByteArray{};
        usage.received += data.size();
        if (reply->error() != QNetworkReply::NoError
            || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
            return finish(fallback);
        receive(QJsonDocument::fromJson(data).object());
    });
}

void HistoryLookup::embed()
{
    QJsonArray texts{query};
    for (const auto &row : std::as_const(candidates))
        texts.append(document(row, query));
    post("embeddings", {{"model", embeddingModel}, {"input", texts}},
         [this](const QJsonObject &response) { rerank(response); });
}

void HistoryLookup::rerank(const QJsonObject &response)
{
    const auto data = response["data"].toArray();
    if (data.size() != candidates.size() + 1)
        return finish(fallback);
    QList<QList<double>> vectors(data.size());
    for (const QJsonValue item : data) {
        const int index = item["index"].toInt(-1);
        const auto values = item["embedding"].toArray();
        if (index < 0 || index >= vectors.size() || !vectors[index].isEmpty() || values.isEmpty())
            return finish(fallback);
        double norm = 0;
        for (const auto value : values) {
            if (!value.isDouble())
                return finish(fallback);
            const double x = value.toDouble();
            norm += x * x;
            vectors[index].append(x);
        }
        if (norm == 0 || !std::isfinite(norm))
            return finish(fallback);
        for (double &x : vectors[index])
            x /= std::sqrt(norm);
    }
    QList<double> similarity;
    const auto &needle = vectors.first();
    for (int i = 1; i < vectors.size(); ++i) {
        if (vectors[i].size() != needle.size())
            return finish(fallback);
        similarity.append(std::inner_product(needle.begin(), needle.end(), vectors[i].begin(), 0.0));
    }
    Rows best;
    QJsonArray documents;
    for (int i : HistoryRanking::ranked(similarity).mid(0, 10)) {
        best.append(candidates[i]);
        documents.append(document(candidates[i], query));
    }
    post("rerank", {{"model", rerankModel}, {"query", query}, {"documents", documents}, {"top_n", resultLimit}},
         [this, best](const QJsonObject &result) {
        QList<HistoryHit> rows;
        QSet<int> seen;
        for (const QJsonValue item : result["results"].toArray()) {
            const auto index = item["index"].toInt(-1);
            if (index < 0 || index >= best.size() || seen.contains(index))
                return finish(fallback);
            seen.insert(index);
            const auto &row = best[index];
            rows.append({row.id, excerpt(row.source, query), excerpt(row.translation, query)});
            if (rows.size() == resultLimit)
                break;
        }
        finish(rows.isEmpty() ? fallback : rows, !rows.isEmpty());
    });
}

void HistoryLookup::finish(const QList<HistoryHit> &rows, bool reranked)
{
    QList<qint64> ids;
    for (const auto &row : rows)
        ids.prepend(row.id);
    if (!ids.isEmpty())
        reader->touch(ids);
    done({semantic ? semanticHistory().name : localHistory().name, query, language, rows,
          semantic && !reranked && !candidates.isEmpty()});
}
}
