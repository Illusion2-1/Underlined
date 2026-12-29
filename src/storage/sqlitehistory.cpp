#include "sqlitehistory.h"
#include "appsettings.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QUuid>

SqliteHistory::SqliteHistory() : connection(QUuid::createUuid().toString())
{
    const QDir directory(AppSettings::directory());
    if (!directory.mkpath("."))
        return;
    const auto path = directory.filePath("history.sqlite");
    auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
    db.setDatabaseName(path);
    if (!db.open())
        return;
#ifdef Q_OS_UNIX
    if (!QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner))
        return;
#endif
    QSqlQuery query(db);
    ready = query.exec("PRAGMA secure_delete=ON")
        && query.exec("CREATE TABLE IF NOT EXISTS history (id INTEGER PRIMARY KEY AUTOINCREMENT,"
                      "source TEXT NOT NULL, translation TEXT NOT NULL, lang TEXT NOT NULL,"
                      "target TEXT NOT NULL, stamp INTEGER NOT NULL, accessed INTEGER NOT NULL,"
                      "hits INTEGER NOT NULL DEFAULT 1, UNIQUE(source,translation,lang,target))")
        && query.exec("CREATE INDEX IF NOT EXISTS history_access ON history(accessed)");
}

SqliteHistory::~SqliteHistory()
{
    if (QSqlDatabase::contains(connection))
        QSqlDatabase::removeDatabase(connection);
}

bool SqliteHistory::configure(const HistoryPolicy &next)
{
    if (!ready || next.limit < 0 || next.limit > HistoryPolicy::maximum
        || !HistoryPolicy::policies.contains(next.eviction))
        return false;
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
    QSqlQuery query(QSqlDatabase::database(connection));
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
    auto db = QSqlDatabase::database(connection);
    if (!db.transaction())
        return false;
    // Access sequence, unlike wall time, remains ordered across rapid reads and clock changes.
    QSqlQuery query(db);
    query.prepare("INSERT INTO history(source,translation,lang,target,stamp,accessed) "
                  "VALUES(?,?,?,?,?,(SELECT IFNULL(MAX(accessed),0)+1 FROM history)) "
                  "ON CONFLICT(source,translation,lang,target) DO UPDATE SET "
                  "stamp=excluded.stamp, accessed=excluded.accessed, hits=hits+1");
    query.addBindValue(source);
    query.addBindValue(translation);
    query.addBindValue(from);
    query.addBindValue(target);
    query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    if (query.exec() && trim(true) && db.commit())
        return true;
    db.rollback();
    return false;
}

QList<HistoryEntry> SqliteHistory::entries(const QString &target) const
{
    QList<HistoryEntry> rows;
    if (!ready)
        return rows;
    QSqlQuery query(QSqlDatabase::database(connection));
    QString sql = "SELECT id,source,translation,lang,target,stamp FROM history";
    if (!target.isEmpty())
        sql += " WHERE target=?";
    query.prepare(sql + " ORDER BY stamp DESC, id DESC");
    if (!target.isEmpty())
        query.addBindValue(target);
    if (query.exec()) {
        while (query.next())
            rows.append({query.value(0).toLongLong(), query.value(1).toString(), query.value(2).toString(),
                         query.value(3).toString(), query.value(4).toString(), query.value(5).toLongLong()});
    }
    return rows;
}

bool SqliteHistory::touch(const QList<qint64> &ids)
{
    if (!ready)
        return false;
    auto db = QSqlDatabase::database(connection);
    if (!db.transaction())
        return false;
    QSqlQuery query(db);
    query.prepare("UPDATE history SET hits=hits+1, accessed=(SELECT MAX(accessed)+1 FROM history) WHERE id=?");
    for (auto id : ids) {
        query.bindValue(0, id);
        if (!query.exec()) {
            db.rollback();
            return false;
        }
    }
    if (db.commit())
        return true;
    db.rollback();
    return false;
}

bool SqliteHistory::remove(qint64 id)
{
    if (!ready)
        return false;
    QSqlQuery query(QSqlDatabase::database(connection));
    query.prepare("DELETE FROM history WHERE id=?");
    query.addBindValue(id);
    return query.exec();
}

bool SqliteHistory::clear()
{
    return ready && QSqlQuery(QSqlDatabase::database(connection)).exec("DELETE FROM history");
}
