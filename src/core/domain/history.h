#pragma once

#include <QStringList>

struct HistoryPolicy {
    static constexpr int maximum = 5000;
    inline static const QStringList policies{"FIFO", "LRU", "LFU"};
    int limit = 500;
    QString eviction = "FIFO";
    bool allowModel = false;

    bool valid() const { return limit >= 0 && limit <= maximum && policies.contains(eviction); }
    bool permitsSearch() const { return allowModel && limit > 0; }
};

struct HistoryEntry {
    qint64 id;
    QString source;
    QString translation;
    QString from;
    QString target;
    qint64 timestamp;
    int rating = 0; // 0 is unrated. 1 and 2 are excluded from model searches.
    bool edited = false;
};
