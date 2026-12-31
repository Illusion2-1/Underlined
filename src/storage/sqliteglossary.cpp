#include "sqliteglossary.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <utility>

namespace {
QString encodeUsage(const TermUsage &usage)
{
    return usage.isEmpty() ? QStringLiteral("")
        : QString::fromUtf8(QJsonDocument(usage.toJson()).toJson(QJsonDocument::Compact));
}

bool readUsage(const QVariant &value, const QString &primary, TermUsage &usage)
{
    const auto bytes = value.toByteArray();
    if (bytes.isEmpty())
        return true;
    const auto decoded = TermUsage::parse(QJsonDocument::fromJson(bytes).object());
    if (!decoded || !decoded->validFor(primary))
        return false;
    usage = *decoded;
    return true;
}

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

bool SqliteGlossary::initializeSchema()
{
    QSqlQuery query(connection.database());
    if (!query.exec("PRAGMA user_version") || !query.next())
        return false;
    const int version = query.value(0).toInt();
    query.finish();
    if (version == 4)
        return true;
    if (version < 0 || version > 3 || (version == 0 && !createModelTable()))
        return false;
    if (version < 2 && !execute("ALTER TABLE glossary_models ADD COLUMN reasoning_effort TEXT NOT NULL DEFAULT ''"))
        return false;
    if (version < 3 && !execute("ALTER TABLE terms ADD COLUMN sense_data TEXT NOT NULL DEFAULT ''"))
        return false;
    return execute("ALTER TABLE books ADD COLUMN rules TEXT NOT NULL DEFAULT ''")
        && execute("PRAGMA user_version=4");
}

bool SqliteGlossary::createModelTable()
{
    QSqlQuery query(connection.database());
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
    QSqlQuery query(connection.database());
    return run(query, sql, values);
}

bool SqliteGlossary::load(GlossarySnapshot &snapshot, const QString &language)
{
    snapshot = {};
    snapshot.language = language;
    if (!connection.ensureOpen("glossaries.sqlite", [this] {
            return execute("PRAGMA foreign_keys=ON") && connection.transaction([this] { return initializeSchema(); });
        }))
        return false;

    QSqlQuery query(connection.database());
    query.setForwardOnly(true);
    if (!query.exec("SELECT id,name,description,threshold,active,rules FROM books ORDER BY id"))
        return false;
    while (query.next()) {
        GlossaryBook book{query.value(0).toInt(), query.value(1).toString()};
        snapshot.books.append(book);
        if (query.value(4).toBool()) {
            book.description = query.value(2).toString();
            book.threshold = query.value(3).toInt();
            book.rules = query.value(5).toString();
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
                    "(SELECT count(*) FROM contexts WHERE term=terms.id),sense_data FROM terms "
                    "WHERE book=? AND language=? ORDER BY id DESC", {snapshot.active.id, language}))
        return false;
    QList<GlossaryTerm> entries;
    while (query.next()) {
        entries.append({query.value(0).toInt(), query.value(1).toString(), query.value(2).toString(),
                        query.value(3).toBool(), query.value(4).toInt()});
        if (!readUsage(query.value(5), entries.last().translation, entries.last().usage))
            return false;
    }
    snapshot.setEntries(std::move(entries));
    return true;
}

QStringList SqliteGlossary::contexts(int active, const QString &language, int termId) const
{
    // Fetch summaries only for a single editor or resolution, never the whole book.
    QSqlQuery query(connection.database());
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
    QSqlQuery query(connection.database());
    query.setForwardOnly(true);
    if (!run(query, "SELECT language,source,translation,automatic,sense_data FROM terms WHERE book=? ORDER BY id", {bookId}))
        return false;
    terms.clear();
    while (query.next()) {
        terms.append({query.value(0).toString(), query.value(1).toString(), query.value(2).toString(),
                      query.value(3).toBool()});
        if (!readUsage(query.value(4), terms.last().translation, terms.last().usage))
            return false;
    }
    return !query.lastError().isValid();
}

bool SqliteGlossary::copyContexts(int target, const ContextCopy &copy)
{
    QSqlQuery query(connection.database());
    if (target == copy.from || !run(query, "SELECT id,source,translation,automatic FROM terms "
                                         "WHERE book=? AND language=?", {copy.from, copy.language}))
        return false;
    QList<GlossaryTerm> entries;
    while (query.next())
        entries.append({query.value(0).toInt(), query.value(1).toString(), query.value(2).toString(),
                        query.value(3).toBool()});
    if (query.lastError().isValid())
        return false;
    GlossarySnapshot source;
    source.setEntries(std::move(entries));
    // Resolve spelling variants just like a lookup. Collect IDs before modifying contexts.
    if (!run(query, "SELECT id,source,translation FROM terms WHERE book=? AND language=? AND translation<>'' "
                    "AND NOT EXISTS(SELECT 1 FROM contexts WHERE term=terms.id)", {target, copy.language}))
        return false;
    QList<QPair<int, int>> pairs;
    while (query.next()) {
        const auto *entry = source.effective(query.value(1).toString());
        if (entry && entry->translation == query.value(2).toString())
            pairs.append({query.value(0).toInt(), entry->id});
    }
    if (query.lastError().isValid())
        return false;
    for (const auto &pair : std::as_const(pairs)) {
        if (!execute("INSERT INTO contexts(term,fingerprint,summary) "
                     "SELECT ?,fingerprint,summary FROM contexts WHERE term=? ORDER BY rowid LIMIT 20",
                     {pair.first, pair.second}))
            return false;
    }
    return true;
}

bool SqliteGlossary::saveBook(const GlossaryBook &book, const QList<SharedTerm> &initial, const ContextCopy &copy)
{
    if ((book.id && !initial.isEmpty()) || (!book.id && copy.from))
        return false;
    const QVariantList fields{book.name, book.description, book.threshold, book.rules};
    return connection.transaction([&] {
        QSqlQuery query(connection.database());
        int id = book.id;
        if (id) {
            if (!run(query, "UPDATE books SET name=?,description=?,threshold=?,rules=? WHERE id=? AND active=1",
                     fields + QVariantList{id}) || query.numRowsAffected() != 1)
                return false;
            if (copy.from && !copyContexts(id, copy))
                return false;
        } else {
            if (!execute("UPDATE books SET active=0 WHERE active=1")
                || !run(query, "INSERT INTO books(name,description,threshold,rules,active) VALUES(?,?,?,?,1)", fields))
                return false;
            id = query.lastInsertId().toInt();
            if (!initial.isEmpty()) {
                if (!query.prepare("INSERT INTO terms(book,language,source,translation,automatic,sense_data) "
                                   "VALUES(?,?,?,?,?,?)"))
                    return false;
                for (const auto &term : initial) {
                    if (!term.usage.validFor(term.translation))
                        return false;
                    query.bindValue(0, id);
                    query.bindValue(1, term.language);
                    query.bindValue(2, term.source);
                    query.bindValue(3, term.translation.isEmpty() ? QStringLiteral("") : term.translation);
                    query.bindValue(4, term.automatic);
                    query.bindValue(5, encodeUsage(term.usage));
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
    return connection.transaction([&] {
        return execute("UPDATE books SET active=0 WHERE active=1")
            && (!id || execute("UPDATE books SET active=1 WHERE id=?", {id}));
    });
}

bool SqliteGlossary::removeBook(int id)
{
    return connection.transaction([&] { return execute("DELETE FROM books WHERE id=? AND active=1", {id}); });
}

bool SqliteGlossary::saveTerm(int bookId, const QString &language, const GlossaryTerm &term, bool clearContexts)
{
    if (!term.usage.validFor(term.translation))
        return false;
    const auto usage = encodeUsage(term.usage);
    return connection.transaction([&] {
        if (!term.id)
            return execute("INSERT INTO terms(book,language,source,translation,sense_data) VALUES(?,?,?,?,?)",
                           {bookId, language, term.source, term.translation, usage});
        if (clearContexts && !execute("DELETE FROM contexts WHERE term=?", {term.id}))
            return false;
        return execute("UPDATE terms SET source=?,translation=?,sense_data=?,automatic=0 WHERE id=? AND book=? AND language=?",
                       {term.source, term.translation, usage, term.id, bookId, language});
    });
}

bool SqliteGlossary::removeTerm(int bookId, const QString &language, int id)
{
    return connection.transaction([&] {
        return execute("DELETE FROM terms WHERE id=? AND book=? AND language=?", {id, bookId, language});
    });
}

bool SqliteGlossary::record(int active, const QString &language, const QString &source,
                            const QList<TermObservation> &observations)
{
    const auto fingerprint = QCryptographicHash::hash(source.simplified().toUtf8(), QCryptographicHash::Sha256);
    return connection.transaction([&] {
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
    if (!term.usage.validFor(term.translation))
        return false;
    return connection.transaction([&] {
        return execute("UPDATE terms SET translation=?,sense_data=?,automatic=1 WHERE id=? AND book=? AND language=? "
                       "AND source=? AND translation='' AND book IN "
                       "(SELECT id FROM books WHERE active=1 AND description=?)",
                       {term.translation, encodeUsage(term.usage), term.termId, term.bookId, term.language,
                        term.source, term.description});
    });
}
