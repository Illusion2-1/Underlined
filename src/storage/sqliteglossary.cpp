#include "sqliteglossary.h"
#include "appsettings.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlError>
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
    return execute("PRAGMA foreign_keys=ON") && transaction([this] { return initializeSchema(); });
}

bool SqliteGlossary::initializeSchema()
{
    QSqlQuery query(QSqlDatabase::database(connection));
    if (!query.exec("PRAGMA user_version") || !query.next())
        return false;
    const int version = query.value(0).toInt();
    query.finish();
    if (version == 2)
        return true;
    if (version < 0 || version > 2 || (version == 0 && !createModelTable()))
        return false;
    return execute("ALTER TABLE glossary_models ADD COLUMN reasoning_effort TEXT NOT NULL DEFAULT ''")
        && execute("PRAGMA user_version=2");
}

bool SqliteGlossary::createModelTable()
{
    QSqlQuery query(QSqlDatabase::database(connection));
    // Version zero covers both new installations and the original unversioned schema.
    if (!execute("CREATE TABLE IF NOT EXISTS books (id INTEGER PRIMARY KEY AUTOINCREMENT,"
                 "name TEXT NOT NULL UNIQUE, description TEXT NOT NULL, threshold INTEGER NOT NULL,"
                 "active INTEGER DEFAULT 0)")
        || !execute("CREATE UNIQUE INDEX IF NOT EXISTS one_active ON books(active) WHERE active=1")
        || !execute("CREATE TABLE IF NOT EXISTS terms (id INTEGER PRIMARY KEY AUTOINCREMENT,"
                    "book INTEGER NOT NULL REFERENCES books ON DELETE CASCADE, language TEXT NOT NULL,"
                    "source TEXT NOT NULL, translation TEXT NOT NULL DEFAULT '', automatic INTEGER DEFAULT 0,"
                    "UNIQUE(book,language,source))")
        || !execute("CREATE TABLE IF NOT EXISTS contexts (term INTEGER NOT NULL REFERENCES terms ON DELETE CASCADE,"
                    "fingerprint BLOB NOT NULL, summary TEXT NOT NULL, UNIQUE(term,fingerprint))")
        || !execute("CREATE TABLE glossary_models (book_id INTEGER NOT NULL REFERENCES books ON DELETE CASCADE,"
                    "provider_id TEXT NOT NULL, model TEXT NOT NULL, PRIMARY KEY(book_id,provider_id))"))
        return false;

    if (!query.exec("PRAGMA table_info(books)"))
        return false;
    QStringList columns;
    while (query.next())
        columns.append(query.value(1).toString());
    query.finish();
    // Copy every book once, including inactive ones. Clearing an override must survive reopening.
    if (columns.contains("api_model")
        && !execute("INSERT INTO glossary_models SELECT id,'openai-responses',api_model FROM books WHERE api_model<>''"))
        return false;
    if (columns.contains("chat_model")
        && !execute("INSERT INTO glossary_models SELECT id,'chatgpt',chat_model FROM books WHERE chat_model<>''"))
        return false;
    return true;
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
    snapshot = {};
    snapshot.language = language;
    if (!QSqlDatabase::contains(connection) && !open()) {
        if (QSqlDatabase::contains(connection))
            QSqlDatabase::removeDatabase(connection);
        return false;
    }

    QSqlQuery query(QSqlDatabase::database(connection));
    if (!query.exec("SELECT id,name,description,threshold,active FROM books ORDER BY id"))
        return false;
    while (query.next()) {
        GlossaryBook book{query.value(0).toInt(), query.value(1).toString()};
        snapshot.books.append(book);
        if (query.value(4).toBool()) {
            book.description = query.value(2).toString();
            book.threshold = query.value(3).toInt();
            snapshot.active = book;
        }
    }
    if (!snapshot.active.id)
        return true;
    if (!run(query, "SELECT provider_id,model,reasoning_effort FROM glossary_models WHERE book_id=?", {snapshot.active.id}))
        return false;
    while (query.next()) {
        const auto provider = query.value(0).toString();
        const auto model = query.value(1).toString();
        const auto effort = query.value(2).toString();
        if (!model.isEmpty())
            snapshot.active.models.insert(provider, model);
        if (!effort.isEmpty())
            snapshot.active.reasoningEfforts.insert(provider, effort);
    }

    if (!run(query, "SELECT id,source,translation,automatic,"
                    "(SELECT count(*) FROM contexts WHERE term=terms.id) FROM terms "
                    "WHERE book=? AND language=? ORDER BY id DESC", {snapshot.active.id, language}))
        return false;
    QList<GlossaryTerm> entries;
    while (query.next()) {
        entries.append({query.value(0).toInt(), query.value(1).toString(), query.value(2).toString(),
                        query.value(3).toBool(), query.value(4).toInt()});
    }
    snapshot.setEntries(std::move(entries));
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

bool SqliteGlossary::sharedTerms(int bookId, QList<SharedTerm> &terms) const
{
    // Re-create in original order so the oldest automatic variant still wins.
    QSqlQuery query(QSqlDatabase::database(connection));
    if (!run(query, "SELECT language,source,translation,automatic FROM terms WHERE book=? ORDER BY id", {bookId}))
        return false;
    terms.clear();
    while (query.next())
        terms.append({query.value(0).toString(), query.value(1).toString(), query.value(2).toString(),
                      query.value(3).toBool()});
    return !query.lastError().isValid();
}

bool SqliteGlossary::saveBook(const GlossaryBook &book, const QList<SharedTerm> &initial)
{
    if (book.id && !initial.isEmpty())
        return false;
    const QVariantList fields{book.name, book.description, book.threshold};
    return transaction([&] {
        QSqlQuery query(QSqlDatabase::database(connection));
        int id = book.id;
        if (id) {
            if (!run(query, "UPDATE books SET name=?,description=?,threshold=? WHERE id=? AND active=1",
                     fields + QVariantList{id}) || query.numRowsAffected() != 1)
                return false;
        } else {
            if (!execute("UPDATE books SET active=0 WHERE active=1")
                || !run(query, "INSERT INTO books(name,description,threshold,active) VALUES(?,?,?,1)", fields))
                return false;
            id = query.lastInsertId().toInt();
            if (!initial.isEmpty()) {
                if (!query.prepare("INSERT INTO terms(book,language,source,translation,automatic) VALUES(?,?,?,?,?)"))
                    return false;
                for (const auto &term : initial) {
                    query.bindValue(0, id);
                    query.bindValue(1, term.language);
                    query.bindValue(2, term.source);
                    query.bindValue(3, term.translation.isEmpty() ? QStringLiteral("") : term.translation);
                    query.bindValue(4, term.automatic);
                    if (!query.exec())
                        return false;
                }
            }
        }
        for (auto it = book.models.cbegin(); it != book.models.cend(); ++it) {
            const auto effort = book.reasoningEfforts.value(it.key());
            if (it.value().isEmpty() && effort.isEmpty()) {
                if (!execute("DELETE FROM glossary_models WHERE book_id=? AND provider_id=?", {id, it.key()}))
                    return false;
            } else if (!execute("INSERT INTO glossary_models(book_id,provider_id,model,reasoning_effort) "
                                "VALUES(?,?,?,?) ON CONFLICT(book_id,provider_id) DO UPDATE SET "
                                "model=excluded.model,reasoning_effort=excluded.reasoning_effort",
                                {id, it.key(), it.value(), effort})) {
                return false;
            }
        }
        return true;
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
