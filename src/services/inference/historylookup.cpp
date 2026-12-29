#include "historylookup.h"
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSet>
#include <QTimer>
#include <QtConcurrentRun>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace Inference {
namespace {
using Rows = QList<HistoryEntry>;
constexpr int resultLimit = 5;
constexpr int candidateLimit = 24;

QString excerpt(const QString &text, const QString &query)
{
    constexpr int limit = 500;
    if (text.size() <= limit)
        return text;
    const auto hit = text.indexOf(query, 0, Qt::CaseInsensitive);
    auto start = qBound<qsizetype>(0, hit - (limit - query.size()) / 2, text.size() - limit);
    if (text[start].isLowSurrogate())
        ++start;
    auto result = text.mid(start, limit);
    if (!result.isEmpty() && result.back().isHighSurrogate())
        result.chop(1);
    return result;
}

QString document(const HistoryEntry &row, const QString &query)
{
    return excerpt(row.source, query) + '\n' + excerpt(row.translation, query);
}

// Sparse character bigrams work without a language-specific word segmenter.
QHash<quint64, int> vectorize(const QString &text)
{
    const auto chars = text.toUcs4();
    QHash<quint64, int> counts;
    for (int i = 1; i < chars.size(); ++i)
        ++counts[(quint64(chars[i - 1]) << 32) | chars[i]];
    return counts;
}

QList<int> ranked(const QList<double> &scores)
{
    QList<int> order(scores.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return scores[a] > scores[b]; });
    return order;
}

struct Matches { Rows local; Rows shortlist; };

Matches match(const Rows &rows, const QString &query)
{
    const auto phrase = query.toCaseFolded();
    const auto words = phrase.split(' ', Qt::SkipEmptyParts);
    const auto terms = vectorize(phrase);
    QList<double> cosine, keyword;
    double queryNorm = 0;
    for (int n : terms)
        queryNorm += n * n;
    for (const auto &row : rows) {
        const auto text = (row.source + '\n' + row.translation).simplified().toCaseFolded();
        const auto counts = vectorize(text);
        double dot = 0, norm = 0;
        for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
            dot += it.value() * terms.value(it.key());
            norm += double(it.value()) * it.value();
        }
        cosine.append(dot ? dot / std::sqrt(norm * queryNorm) : 0);
        double score = text.contains(phrase) ? words.size() + 1 : 0;
        for (const auto &word : words)
            score += text.contains(word);
        keyword.append(score);
    }
    QList<double> fused(rows.size(), 0);
    for (const auto *scores : {&cosine, &keyword}) {
        const auto order = ranked(*scores);
        for (int i = 0; i < order.size() && scores->at(order[i]) > 0; ++i)
            fused[order[i]] += 1.0 / (61 + i);
    }
    Matches matches;
    // Include recent entries for semantic recall even when the query shares no characters.
    for (int i : ranked(fused)) {
        if (fused[i] > 0 && matches.local.size() < resultLimit)
            matches.local.append(rows[i]);
        matches.shortlist.append(rows[i]);
        if (matches.shortlist.size() == candidateLimit)
            break;
    }
    return matches;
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

void HistoryLookup::start(const HistorySearch &search, std::function<void(QJsonObject)> callback)
{
    query = search.query;
    done = std::move(callback);
    auto *worker = new QFutureWatcher<Matches>(this);
    connect(worker, &QFutureWatcherBase::finished, this, [this, worker, remote = search.remote] {
        const auto matches = worker->result();
        worker->deleteLater();
        fallback = matches.local;
        candidates = matches.shortlist;
        if (remote && !candidates.isEmpty())
            embed();
        else
            finish(fallback);
    });
    // Keep SQLite on its owning thread. Only immutable values enter the worker.
    worker->setFuture(QtConcurrent::run(match, reader->entries(language), query));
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
    for (int i : ranked(similarity).mid(0, 10)) {
        best.append(candidates[i]);
        documents.append(document(candidates[i], query));
    }
    post("rerank", {{"model", rerankModel}, {"query", query}, {"documents", documents}, {"top_n", resultLimit}},
         [this, best](const QJsonObject &result) {
        Rows rows;
        QSet<int> seen;
        for (const QJsonValue item : result["results"].toArray()) {
            const auto index = item["index"].toInt(-1);
            if (index < 0 || index >= best.size() || seen.contains(index))
                return finish(fallback);
            seen.insert(index);
            rows.append(best[index]);
            if (rows.size() == resultLimit)
                break;
        }
        finish(rows.isEmpty() ? fallback : rows);
    });
}

void HistoryLookup::finish(const Rows &rows)
{
    QJsonArray examples;
    QList<qint64> ids;
    for (const auto &row : rows) {
        examples.append(QJsonObject{{"source", excerpt(row.source, query)},
                                    {"translation", excerpt(row.translation, query)}});
        ids.prepend(row.id);
    }
    if (!ids.isEmpty())
        reader->touch(ids);
    done({{"examples", examples}});
}
}
