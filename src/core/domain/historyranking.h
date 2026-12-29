#pragma once

#include "core/ports/history.h"

struct HistoryHit {
    qint64 id;
    QString source;
    QString translation;
    double cosine = 0;
    double keyword = 0;
    double rrf = 0;
};

struct HistoryReport {
    QString tool;
    QString query;
    QString target;
    QList<HistoryHit> examples;
    bool fallback = false;
};

namespace HistoryRanking {
constexpr int resultLimit = 5;
struct Matches {
    QList<HistoryHit> local;
    QList<HistoryEntry> shortlist;
};

QString excerpt(const QString &text, const QString &query);
QList<int> ranked(const QList<double> &scores);
Matches match(const QList<HistoryEntry> &rows, const QString &query);
}
