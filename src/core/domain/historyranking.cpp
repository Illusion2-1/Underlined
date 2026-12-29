#include "historyranking.h"
#include <QHash>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace HistoryRanking {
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

// Sparse character bigrams work without a language-specific word segmenter.
static QHash<quint64, int> vectorize(const QString &text)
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

Matches match(const QList<HistoryEntry> &rows, const QString &query)
{
    constexpr int candidateLimit = 24;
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
        const auto &row = rows[i];
        if (fused[i] > 0 && matches.local.size() < resultLimit)
            matches.local.append({row.id, excerpt(row.source, query), excerpt(row.translation, query),
                                  cosine[i], keyword[i], fused[i]});
        matches.shortlist.append(row);
        if (matches.shortlist.size() == candidateLimit)
            break;
    }
    return matches;
}
}
