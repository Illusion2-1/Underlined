#pragma once

#include "core/domain/history.h"

class HistoryReader
{
public:
    virtual ~HistoryReader() = default;
    virtual QList<HistoryEntry> entries(const QString &target = {}) const = 0;
    virtual bool touch(const QList<qint64> &ids) = 0;
};
