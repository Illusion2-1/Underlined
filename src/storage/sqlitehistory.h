#pragma once

#include "sqliteconnection.h"
#include "core/ports/history.h"
#include <optional>

class SqliteHistory final : public HistoryReader
{
public:
    SqliteHistory();
    bool configure(const HistoryPolicy &policy);
    bool record(const QString &source, const QString &translation, const QString &from, const QString &target);
    QList<HistoryEntry> entries(const QString &target = {}) const override;
    std::optional<HistoryEntry> latest() const;
    bool touch(const QList<qint64> &ids) override;
    bool update(qint64 id, const QString &source, const QString &translation, int rating);
    quint64 revision() const override { return generation; }
    bool permitsSearch() const override { return policy.permitsSearch(); }
    bool remove(qint64 id);
    bool clear();
    bool available() const { return ready; }

private:
    QList<HistoryEntry> select(const QString &target, bool latestOnly) const;
    bool trim(bool recording = false);
    SqliteConnection connection;
    HistoryPolicy policy;
    quint64 generation = 0;
    bool ready = false;
};
