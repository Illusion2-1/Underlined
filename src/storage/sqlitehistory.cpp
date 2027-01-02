#include "sqlitehistory.h"
#include <QDateTime>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlRecord>

SqliteHistory::SqliteHistory()
{
    ready = connection.ensureOpen("history.sqlite", [this] {
        QSqlQuery query(connection.database());
        if (!query.exec("PRAGMA secure_delete=ON")
            || !query.exec("CREATE TABLE IF NOT EXISTS history (id INTEGER PRIMARY KEY AUTOINCREMENT,"
                          "source TEXT NOT NULL, translation TEXT NOT NULL, lang TEXT NOT NULL,"
                          "target TEXT NOT NULL, stamp INTEGER NOT NULL, accessed INTEGER NOT NULL,"
                          "hits INTEGER NOT NULL DEFAULT 1, UNIQUE(source,translation,lang,target))")
            || !query.exec("CREATE INDEX IF NOT EXISTS history_access ON history(accessed)"))
            return false;
        const auto fields = connection.database().record("history");
        return (fields.contains("rating") || query.exec("ALTER TABLE history ADD COLUMN rating INTEGER NOT NULL DEFAULT 0"))
            && (fields.contains("edited") || query.exec("ALTER TABLE history ADD COLUMN edited INTEGER NOT NULL DEFAULT 0"));
    });
}

bool SqliteHistory::configure(const HistoryPolicy &next)
{
    if (!ready || !next.valid())
        return false;
    ++generation;
    policy = next;
    return trim();
}

bool SqliteHistory::trim(bool recording)
{
    QString order = policy.eviction == "LFU" ? "hits DESC, accessed DESC"
                  : policy.eviction == "LRU" ? "accessed DESC" : "id DESC";
    // Admit the new translation even when every existing entry has multiple hits.
    if (recording && policy.eviction == "LFU")
        order.prepend("(accessed=(SELECT MAX(accessed) FROM history)) DESC, ");
    QSqlQuery query(connection.database());
    query.prepare(QString("DELETE FROM history WHERE id IN (SELECT id FROM history "
                          "ORDER BY %1 LIMIT -1 OFFSET ?)").arg(order));
    query.addBindValue(policy.limit);
    return query.exec();
}

bool SqliteHistory::record(const QString &source, const QString &translation,
                           const QString &from, const QString &target)
{
    if (!ready || source.isEmpty() || translation.isEmpty())
        return false;
    if (!policy.limit)
        return true;
    return connection.transaction([&] {
        // Access sequence, unlike wall time, remains ordered across rapid reads and clock changes.
        QSqlQuery query(connection.database());
        query.prepare("INSERT INTO history(source,translation,lang,target,stamp,accessed) "
                      "VALUES(?,?,?,?,?,(SELECT IFNULL(MAX(accessed),0)+1 FROM history)) "
                      "ON CONFLICT(source,translation,lang,target) DO UPDATE SET "
                      "stamp=excluded.stamp, accessed=excluded.accessed, hits=hits+1");
        query.addBindValue(source);
        query.addBindValue(translation);
        query.addBindValue(from);
        query.addBindValue(target);
        query.addBindValue(QDateTime::currentMSecsSinceEpoch());
        return query.exec() && trim(true);
    });
}

QList<HistoryEntry> SqliteHistory::entries(const QString &target) const
{
    return select(target, false);
}

std::optional<HistoryEntry> SqliteHistory::latest() const
{
    const auto rows = select({}, true);
    if (rows.isEmpty())
        return std::nullopt;
    return rows.first();
}

QList<HistoryEntry> SqliteHistory::select(const QString &target, bool latestOnly) const
{
    QList<HistoryEntry> rows;
    if (!ready)
        return rows;
    QSqlQuery query(connection.database());
    query.setForwardOnly(true);
    QString sql = "SELECT id,source,translation,lang,target,stamp,rating,edited FROM history";
    if (!target.isEmpty())
        sql += " WHERE target=?";
    sql += " ORDER BY stamp DESC, id DESC";
    if (latestOnly)
        sql += " LIMIT 1";
    query.prepare(sql);
    if (!target.isEmpty())
        query.addBindValue(target);
    if (query.exec()) {
        while (query.next())
            rows.append({query.value(0).toLongLong(), query.value(1).toString(), query.value(2).toString(),
                         query.value(3).toString(), query.value(4).toString(), query.value(5).toLongLong(),
                         query.value(6).toInt(), query.value(7).toBool()});
    }
    return rows;
}

bool SqliteHistory::touch(const QList<qint64> &ids)
{
    if (!ready)
        return false;
    return connection.transaction([&] {
        QSqlQuery query(connection.database());
        query.prepare("UPDATE history SET hits=hits+1, accessed=(SELECT MAX(accessed)+1 FROM history) WHERE id=?");
        for (auto id : ids) {
            query.bindValue(0, id);
            if (!query.exec())
                return false;
        }
        return true;
    });
}

bool SqliteHistory::update(qint64 id, const QString &source, const QString &translation, int rating)
{
    if (!ready || source.trimmed().isEmpty() || translation.trimmed().isEmpty() || rating < 0 || rating > 5)
        return false;
    QSqlQuery query(connection.database());
    // A correction can coincide with another translation. Keep the edited row's
    // identity and timestamps, and merge the duplicate in the same statement.
    query.prepare("UPDATE OR REPLACE history SET edited=(edited OR source<>? OR translation<>?), "
                  "source=?,translation=?,rating=? WHERE id=?");
    query.addBindValue(source);
    query.addBindValue(translation);
    query.addBindValue(source);
    query.addBindValue(translation);
    query.addBindValue(rating);
    query.addBindValue(id);
    if (!query.exec() || query.numRowsAffected() != 1)
        return false;
    ++generation;
    return true;
}

bool SqliteHistory::remove(qint64 id)
{
    if (!ready)
        return false;
    QSqlQuery query(connection.database());
    query.prepare("DELETE FROM history WHERE id=?");
    query.addBindValue(id);
    if (!query.exec() || query.numRowsAffected() != 1)
        return false;
    ++generation;
    return true;
}

bool SqliteHistory::clear()
{
    if (!ready || !QSqlQuery(connection.database()).exec("DELETE FROM history"))
        return false;
    ++generation;
    return true;
}
