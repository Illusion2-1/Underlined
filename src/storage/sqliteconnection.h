#pragma once

#include <QString>
#include <functional>

class QSqlDatabase;

// Own the named Qt connection, not a database handle that could outlive it.
class SqliteConnection final
{
public:
    SqliteConnection();
    ~SqliteConnection();
    Q_DISABLE_COPY(SqliteConnection)

    bool ensureOpen(const QString &file, const std::function<bool()> &initialize);
    QSqlDatabase database() const;
    bool transaction(const std::function<bool()> &action) const;

private:
    const QString name;
};
