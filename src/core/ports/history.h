#pragma once

#include "core/domain/history.h"

class HistoryReader
{
public:
    virtual ~HistoryReader() = default;
    virtual QList<HistoryEntry> entries(const QString &target = {}) const = 0;
    // Check before each asynchronous handoff of a search snapshot.
    virtual quint64 revision() const { return 0; }
    virtual bool permitsSearch() const { return true; }
    virtual bool touch(const QList<qint64> &ids) = 0;
};
