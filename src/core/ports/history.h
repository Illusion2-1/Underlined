#pragma once

#include <QStringList>

struct HistoryPolicy {
    static constexpr int maximum = 5000;
    inline static const QStringList policies{"FIFO", "LRU", "LFU"};
    int limit = 500;
    QString eviction = "FIFO";
    bool allowModel = false;
    QString embeddingModel;
    QString rerankModel;
};

struct HistoryEntry {
    qint64 id;
    QString source;
    QString translation;
    QString from;
    QString target;
    qint64 timestamp;
};

class HistoryReader
{
public:
    virtual ~HistoryReader() = default;
    virtual QList<HistoryEntry> entries(const QString &target = {}) const = 0;
    virtual bool touch(const QList<qint64> &ids) = 0;
};
