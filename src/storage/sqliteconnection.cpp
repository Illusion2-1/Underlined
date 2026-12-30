#include "sqliteconnection.h"
#include "appsettings.h"
#include <QDir>
#include <QFile>
#include <QScopeGuard>
#include <QSqlDatabase>
#include <QUuid>

SqliteConnection::SqliteConnection() : name(QUuid::createUuid().toString())
{
}

SqliteConnection::~SqliteConnection()
{
    if (QSqlDatabase::contains(name))
        QSqlDatabase::removeDatabase(name);
}

QSqlDatabase SqliteConnection::database() const
{
    return QSqlDatabase::database(name);
}

bool SqliteConnection::ensureOpen(const QString &file, const std::function<bool()> &initialize)
{
    if (QSqlDatabase::contains(name))
        return true;
    const QDir directory(AppSettings::directory());
    if (!directory.mkpath("."))
        return false;
    const auto path = directory.filePath(file);
    // On failure, release all handles before unregistering so initialization can be retried.
    auto cleanup = qScopeGuard([this] { QSqlDatabase::removeDatabase(name); });
    auto db = QSqlDatabase::addDatabase("QSQLITE", name);
    db.setDatabaseName(path);
    if (!db.open())
        return false;
#ifdef Q_OS_UNIX
    if (!QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner))
        return false;
#endif
    if (!initialize())
        return false;
    cleanup.dismiss();
    return true;
}

bool SqliteConnection::transaction(const std::function<bool()> &action) const
{
    auto db = database();
    if (!db.transaction())
        return false;
    auto rollback = qScopeGuard([&db] { db.rollback(); });
    if (!action() || !db.commit())
        return false;
    rollback.dismiss();
    return true;
}
