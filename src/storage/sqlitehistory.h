#pragma once

#include "core/ports/history.h"

class SqliteHistory final : public HistoryReader
{
public:
    SqliteHistory();
    ~SqliteHistory() override;
    bool configure(const HistoryPolicy &policy);
    bool record(const QString &source, const QString &translation, const QString &from, const QString &target);
    QList<HistoryEntry> entries(const QString &target = {}) const override;
    bool touch(const QList<qint64> &ids) override;
    bool remove(qint64 id);
    bool clear();
    bool available() const { return ready; }

private:
    Q_DISABLE_COPY(SqliteHistory)
    bool trim(bool recording = false);
    QString connection;
    HistoryPolicy policy;
    bool ready = false;
};
