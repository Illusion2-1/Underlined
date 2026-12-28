#include "glossary.h"
#include "appsettings.h"
#include "log.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTimer>
#include <QUuid>
#include <algorithm>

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

bool validTerm(const QString &source)
{
    return !source.isEmpty() && source.size() <= 160 && !source.contains('\n') && !source.contains('\r');
}
}

Glossary::Glossary(const RequestFactory &factory)
    : factory(factory), connection(QUuid::createUuid().toString())
{
    queue.setSingleShot(true);
    connect(&queue, &QTimer::timeout, this, &Glossary::resolveNext);
}

Glossary::~Glossary()
{
    cancel();
    if (QSqlDatabase::contains(connection))
        QSqlDatabase::removeDatabase(connection);
}

bool Glossary::open()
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

bool Glossary::execute(const QString &sql, const QVariantList &values) const
{
    QSqlQuery query(QSqlDatabase::database(connection));
    return run(query, sql, values);
}

void Glossary::configure(const Settings &next, bool canInfer)
{
    cancel();
    settings = next;
    inference = canInfer && !settings.offline();
    language = settings.language;
    if (settings.offline()) {
        language = settings.offlineModel.section('_', 1).toUpper();
        if (language == "EN")
            language = "EN-US";
    }
    error.clear();
    if ((!QSqlDatabase::contains(connection) && !open()) || !reload())
        reject("glossary.storage");
    else
        emit changed();
}

bool Glossary::reload()
{
    books.clear();
    entries.clear();
    terms.clear();
    active = 0;
    book.clear();
    QSqlQuery query(QSqlDatabase::database(connection));
    if (!query.exec("SELECT id,name,description,threshold,api_model,chat_model,active FROM books ORDER BY id"))
        return false;
    while (query.next()) {
        const auto id = query.value(0).toInt();
        books.append(QVariantMap{{"id", id}, {"name", query.value(1)}});
        if (query.value(6).toBool()) {
            active = id;
            book = {{"id", id}, {"name", query.value(1)}, {"description", query.value(2)},
                    {"threshold", query.value(3)}, {"apiModel", query.value(4)}, {"chatModel", query.value(5)}};
        }
    }
    if (!active)
        return true;
    if (!run(query, "SELECT id,source,translation,automatic,"
                    "(SELECT count(*) FROM contexts WHERE term=terms.id) FROM terms "
                    "WHERE book=? AND language=? ORDER BY id DESC", {active, language}))
        return false;
    while (query.next()) {
        const auto source = query.value(1).toString();
        entries.append(QVariantMap{{"id", query.value(0)}, {"source", source}, {"translation", query.value(2)},
                                   {"automatic", query.value(3).toBool()}, {"contextCount", query.value(4)}});
        terms.insert(source, query.value(2).toString());
    }
    return true;
}

QStringList Glossary::contexts(int termId) const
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

QVariantMap Glossary::state() const
{
    return {{"books", books}, {"active", active}, {"book", book}, {"entries", entries},
            {"language", language}, {"inference", inference}, {"resolving", resolving},
            {"failed", !failed.isEmpty()}, {"error", error.isEmpty() ? resolutionError : error}};
}

bool Glossary::reject(const char *message)
{
    error = qtTrId(message);
    if (QLatin1String(message) == "glossary.storage")
        Log::write(Log::Warning, "glossary.storage_failed");
    emit changed();
    return false;
}

bool Glossary::change(const std::function<bool()> &action, bool manual)
{
    auto db = QSqlDatabase::database(connection);
    if (!db.transaction())
        return reject("glossary.storage");
    if (!action() || !db.commit()) {
        db.rollback();
        return reject("glossary.storage");
    }
    const bool resume = manual && (queue.isActive() || job);
    const auto previous = active;
    if (manual) {
        cancel();
        emit edited();
    }
    error.clear();
    if (!reload())
        return reject("glossary.storage");
    if (resume && previous == active)
        schedule();
    emit changed();
    return true;
}

bool Glossary::saveBook(int id, const QString &name, const QString &description, int threshold,
                        const QString &provider, const QString &model)
{
    const auto title = name.trimmed();
    if ((id && id != active) || title.isEmpty() || title.size() > 80 || description.size() > 2000
        || threshold < 1 || threshold > 20 || model.size() > 160)
        return reject("glossary.invalid");
    for (const auto &item : books) {
        const auto existing = item.toMap();
        if (existing["id"].toInt() != id && existing["name"] == title)
            return reject("glossary.duplicate");
    }
    const auto previous = id ? book : QVariantMap{};
    const QVariantList fields{title, description.trimmed(), threshold,
        provider == "openai-responses" ? model.trimmed() : previous["apiModel"].toString(),
        provider == "chatgpt" ? model.trimmed() : previous["chatModel"].toString()};
    const bool saved = change([&] {
        if (id)
            return execute("UPDATE books SET name=?,description=?,threshold=?,api_model=?,chat_model=? "
                           "WHERE id=? AND active=1", fields + QVariantList{id});
        return execute("UPDATE books SET active=0 WHERE active=1")
            && execute("INSERT INTO books(name,description,threshold,api_model,chat_model,active) "
                       "VALUES(?,?,?,?,?,1)", fields);
    }, true);
    if (saved && id)
        schedule();
    return saved;
}

bool Glossary::activate(int id)
{
    if (id && std::none_of(books.cbegin(), books.cend(), [id](const QVariant &item) {
            return item.toMap()["id"].toInt() == id;
        }))
        return reject("glossary.invalid");
    return change([&] {
        return execute("UPDATE books SET active=0 WHERE active=1")
            && (!id || execute("UPDATE books SET active=1 WHERE id=?", {id}));
    }, true);
}

bool Glossary::removeBook(int id)
{
    return id && id == active && change([&] {
        return execute("DELETE FROM books WHERE id=? AND active=1", {id});
    }, true);
}

bool Glossary::saveTerm(int id, const QString &source, const QString &translation)
{
    const auto key = source.trimmed();
    const auto value = translation.trimmed();
    if (!active || !validTerm(key) || value.size() > 320)
        return reject("glossary.invalid");
    QVariantMap old;
    for (const auto &item : entries) {
        const auto entry = item.toMap();
        if (entry["id"].toInt() == id)
            old = entry;
        else if (entry["source"] == key)
            return reject("glossary.duplicate");
    }
    if (id && old.isEmpty())
        return reject("glossary.invalid");
    return change([&] {
        if (!id)
            return execute("INSERT INTO terms(book,language,source,translation) VALUES(?,?,?,?)",
                           {active, language, key, value});
        if ((old["source"] != key || (value.isEmpty() && !old["translation"].toString().isEmpty()))
            && !execute("DELETE FROM contexts WHERE term=?", {id}))
            return false;
        return execute("UPDATE terms SET source=?,translation=?,automatic=0 WHERE id=? AND book=? AND language=?",
                       {key, value, id, active, language});
    }, true);
}

bool Glossary::removeTerm(int id)
{
    return active && change([&] {
        return execute("DELETE FROM terms WHERE id=? AND book=? AND language=?", {id, active, language});
    }, true);
}

Terminology Glossary::lookup(const QString &source) const
{
    if (!active)
        return {};
    Terminology result{true, book["description"].toString()};
    // At each starting position prefer the longest complete term. Never apply
    // replacements recursively or match a Latin word inside a larger word.
    QMap<qsizetype, TermMatch> found;
    for (auto it = terms.cbegin(); it != terms.cend(); ++it) {
        const auto &key = it.key();
        for (auto at = TermMatch::find(source, key); at >= 0; at = TermMatch::find(source, key, at + 1)) {
            if (found.value(at).source.size() < key.size())
                found[at] = {at, key, it.value()};
        }
    }
    qsizetype end = 0;
    for (const auto &match : std::as_const(found)) {
        if (match.offset >= end) {
            result.matches << match;
            end = match.offset + match.source.size();
        }
    }
    return result;
}

void Glossary::record(const QString &source, const QList<TermObservation> &observations)
{
    if (!active || !inference || observations.isEmpty())
        return;
    const auto fingerprint = QCryptographicHash::hash(source.simplified().toUtf8(), QCryptographicHash::Sha256);
    const bool saved = change([&] {
        for (const auto &item : observations) {
            if (!validTerm(item.source) || TermMatch::find(source, item.source) < 0 || !terms.value(item.source).isEmpty()
                || item.context.trimmed().isEmpty() || item.context.size() > 480)
                continue;
            const QVariantList key{active, language, item.source};
            if (!execute("INSERT OR IGNORE INTO terms(book,language,source) VALUES(?,?,?)", key)
                || !execute("INSERT OR IGNORE INTO contexts(term,fingerprint,summary) "
                            "SELECT id,?,? FROM terms WHERE book=? AND language=? AND source=? AND translation='' "
                            "AND (SELECT count(*) FROM contexts WHERE term=terms.id)<20",
                            QVariantList{fingerprint, item.context} + key))
                return false;
        }
        return true;
    }, false);
    if (saved)
        schedule();
}

void Glossary::cancel()
{
    queue.stop();
    job.reset();
    resolving = 0;
    resolutionError.clear();
    failed.clear();
}

void Glossary::retry()
{
    failed.clear();
    resolutionError.clear();
    error.clear();
    emit changed();
    schedule();
}

void Glossary::schedule()
{
    // Never start another network operation on the foreground completion stack.
    if (active && inference && !job)
        queue.start(0);
}

void Glossary::resolveNext()
{
    if (!active || !inference || job)
        return;
    for (const auto &item : std::as_const(entries)) {
        const auto entry = item.toMap();
        const int id = entry["id"].toInt();
        if (!entry["translation"].toString().isEmpty() || failed.contains(id)
            || entry["contextCount"].toInt() < book["threshold"].toInt())
            continue;
        Lookup query{View::Translation, entry["source"].toString(), settings, false};
        query.glossary.description = book["description"].toString();
        query.glossary.contexts = contexts(id);
        if (query.glossary.contexts.size() < book["threshold"].toInt()) {
            reject("glossary.storage");
            return;
        }
        query.glossary.model = book[settings.translator == "chatgpt" ? "chatModel" : "apiModel"].toString();
        auto created = factory.create(query);
        if (!created || !*created) {
            failed.insert(id);
            resolutionError = created ? qtTrId("error.create") : created.error();
            emit changed();
            return;
        }
        job = std::move(*created);
        resolving = id;
        connect(job.get(), &Requester::finished, this, [this, id, source = query.text](LookupResult result) {
            auto usage = job->usage();
            usage.service = settings.translator;
            job.release()->deleteLater();
            resolving = 0;
            const auto value = result ? result->translation.trimmed() : QString{};
            usage.failed = value.isEmpty() || value.size() > 320;
            if (usage.failed) {
                failed.insert(id);
                resolutionError = result ? qtTrId("error.translationArgs") : result.error();
                emit changed();
            } else if (!change([&] {
                return execute("UPDATE terms SET translation=?,automatic=1 WHERE id=? AND book=? AND language=? "
                               "AND source=? AND translation='' AND book IN "
                               "(SELECT id FROM books WHERE active=1 AND description=?)",
                               {value, id, active, language, source, book["description"]});
            }, false)) {
                failed.insert(id);
                emit changed();
            }
            schedule();
            emit measured(usage);
        }, Qt::SingleShotConnection);
        emit changed();
        if (job)
            job->start();
        return;
    }
}
