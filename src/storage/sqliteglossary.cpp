#include "sqliteglossary.h"
#include "appsettings.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QUuid>

namespace {
bool run(QSqlQuery &query, const QString &sql, const QVariantList &values = {})
{
    if (!query.prepare(sql))
        return false;
    for (const auto &value : values) {
        // A default-constructed QString otherwise binds as SQL NULL.
        const bool empty = value.typeId() == QMetaType::QString && value.toString().isNull();
        query.addBindValue(empty ? QStringLiteral("") : value);
    }
    return query.exec();
}
}

SqliteGlossary::SqliteGlossary() : connection(QUuid::createUuid().toString())
{
}

SqliteGlossary::~SqliteGlossary()
{
    if (QSqlDatabase::contains(connection))
        QSqlDatabase::removeDatabase(connection);
}

bool SqliteGlossary::open()
{
    const QDir directory(AppSettings::directory());
    if (!directory.mkpath("."))
        return false;
    const auto path = directory.filePath("glossaries.sqlite");
    auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
    db.setDatabaseName(path);
    if (!db.open())
        return false;
#ifdef Q_OS_UNIX
    if (!QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner))
        return false;
#endif
    return execute("PRAGMA foreign_keys=ON")
        && execute("CREATE TABLE IF NOT EXISTS books (id INTEGER PRIMARY KEY AUTOINCREMENT,"
                   "name TEXT NOT NULL UNIQUE, description TEXT NOT NULL, threshold INTEGER NOT NULL,"
                   "api_model TEXT NOT NULL DEFAULT '', chat_model TEXT NOT NULL DEFAULT '', active INTEGER DEFAULT 0)")
        && execute("CREATE UNIQUE INDEX IF NOT EXISTS one_active ON books(active) WHERE active=1")
        && execute("CREATE TABLE IF NOT EXISTS terms (id INTEGER PRIMARY KEY AUTOINCREMENT,"
                   "book INTEGER NOT NULL REFERENCES books ON DELETE CASCADE, language TEXT NOT NULL,"
                   "source TEXT NOT NULL, translation TEXT NOT NULL DEFAULT '', automatic INTEGER DEFAULT 0,"
                   "UNIQUE(book,language,source))")
        && execute("CREATE TABLE IF NOT EXISTS contexts (term INTEGER NOT NULL REFERENCES terms ON DELETE CASCADE,"
                   "fingerprint BLOB NOT NULL, summary TEXT NOT NULL, UNIQUE(term,fingerprint))");
}

bool SqliteGlossary::execute(const QString &sql, const QVariantList &values) const
{
    QSqlQuery query(QSqlDatabase::database(connection));
    return run(query, sql, values);
}

bool SqliteGlossary::transaction(const std::function<bool()> &action)
{
    auto db = QSqlDatabase::database(connection);
    if (!db.transaction())
        return false;
    if (action() && db.commit())
        return true;
    db.rollback();
    return false;
}

bool SqliteGlossary::load(GlossarySnapshot &snapshot, const QString &language)
{
    snapshot = {language};
    if (!QSqlDatabase::contains(connection) && !open())
        return false;

    QSqlQuery query(QSqlDatabase::database(connection));
    if (!query.exec("SELECT id,name,description,threshold,api_model,chat_model,active FROM books ORDER BY id"))
        return false;
    while (query.next()) {
        GlossaryBook book{query.value(0).toInt(), query.value(1).toString()};
        snapshot.books.append(book);
        if (query.value(6).toBool()) {
            book.description = query.value(2).toString();
            book.threshold = query.value(3).toInt();
            // Legacy books share api_model for all providers except ChatGPT.
            book.defaultModel = query.value(4).toString();
            book.models = {{"openai-responses", book.defaultModel},
                           {"chatgpt", query.value(5).toString()}};
            snapshot.active = book;
        }
    }
    if (!snapshot.active.id)
        return true;
    if (!run(query, "SELECT id,source,translation,automatic,"
                    "(SELECT count(*) FROM contexts WHERE term=terms.id) FROM terms "
                    "WHERE book=? AND language=? ORDER BY id DESC", {snapshot.active.id, language}))
        return false;
    while (query.next()) {
        snapshot.entries.append({query.value(0).toInt(), query.value(1).toString(), query.value(2).toString(),
                                 query.value(3).toBool(), query.value(4).toInt()});
    }
    return true;
}

QStringList SqliteGlossary::contexts(int active, const QString &language, int termId) const
{
    // Fetch summaries only for a single editor or resolution, never the whole book.
    QSqlQuery query(QSqlDatabase::database(connection));
    QStringList summaries;
    if (run(query, "SELECT summary FROM contexts c JOIN terms t ON t.id=c.term "
                   "WHERE t.id=? AND book=? AND language=? ORDER BY c.rowid", {termId, active, language})) {
        while (query.next())
            summaries << query.value(0).toString();
    }
    return summaries;
}

bool SqliteGlossary::saveBook(const GlossaryBook &book)
{
    const QVariantList fields{book.name, book.description, book.threshold,
                              book.models.value("openai-responses"), book.models.value("chatgpt")};
    return transaction([&] {
        if (book.id)
            return execute("UPDATE books SET name=?,description=?,threshold=?,api_model=?,chat_model=? "
                           "WHERE id=? AND active=1", fields + QVariantList{book.id});
        return execute("UPDATE books SET active=0 WHERE active=1")
            && execute("INSERT INTO books(name,description,threshold,api_model,chat_model,active) "
                       "VALUES(?,?,?,?,?,1)", fields);
    });
}

bool SqliteGlossary::activate(int id)
{
    return transaction([&] {
        return execute("UPDATE books SET active=0 WHERE active=1")
            && (!id || execute("UPDATE books SET active=1 WHERE id=?", {id}));
    });
}

bool SqliteGlossary::removeBook(int id)
{
    return transaction([&] { return execute("DELETE FROM books WHERE id=? AND active=1", {id}); });
}

bool SqliteGlossary::saveTerm(int bookId, const QString &language, const GlossaryTerm &term, bool clearContexts)
{
    return transaction([&] {
        if (!term.id)
            return execute("INSERT INTO terms(book,language,source,translation) VALUES(?,?,?,?)",
                           {bookId, language, term.source, term.translation});
        if (clearContexts && !execute("DELETE FROM contexts WHERE term=?", {term.id}))
            return false;
        return execute("UPDATE terms SET source=?,translation=?,automatic=0 WHERE id=? AND book=? AND language=?",
                       {term.source, term.translation, term.id, bookId, language});
    });
}

bool SqliteGlossary::removeTerm(int bookId, const QString &language, int id)
{
    return transaction([&] {
        return execute("DELETE FROM terms WHERE id=? AND book=? AND language=?", {id, bookId, language});
    });
}

bool SqliteGlossary::record(int active, const QString &language, const QString &source,
                            const QList<TermObservation> &observations)
{
    const auto fingerprint = QCryptographicHash::hash(source.simplified().toUtf8(), QCryptographicHash::Sha256);
    return transaction([&] {
        for (const auto &item : observations) {
            const QVariantList key{active, language, item.source};
            if (!execute("INSERT OR IGNORE INTO terms(book,language,source) VALUES(?,?,?)", key)
                || !execute("INSERT OR IGNORE INTO contexts(term,fingerprint,summary) "
                            "SELECT id,?,? FROM terms WHERE book=? AND language=? AND source=? AND translation='' "
                            "AND (SELECT count(*) FROM contexts WHERE term=terms.id)<20",
                            QVariantList{fingerprint, item.context} + key))
                return false;
        }
        return true;
    });
}

bool SqliteGlossary::resolve(const TermResolution &term)
{
    return transaction([&] {
        return execute("UPDATE terms SET translation=?,automatic=1 WHERE id=? AND book=? AND language=? "
                       "AND source=? AND translation='' AND book IN "
                       "(SELECT id FROM books WHERE active=1 AND description=?)",
                       {term.translation, term.termId, term.bookId, term.language, term.source, term.description});
    });
}
