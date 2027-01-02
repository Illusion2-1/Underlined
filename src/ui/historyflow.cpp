#include "historyflow.h"
#include "settings.h"
#include "uimodels.h"
#include "core/application/session.h"
#include "core/log.h"
#include "storage/sqlitehistory.h"
#include <QDateTime>
#include <QFutureWatcher>
#include <QtConcurrentRun>

HistoryFlow::HistoryFlow(Session &session, UserSettings &config, const ApiCatalog &catalog)
    : config(config), catalog(catalog), store(std::make_shared<SqliteHistory>())
{
    if (!store->configure(config.current().history))
        Log::write(Log::Warning, "history.open_failed");
    connect(&session, &Session::translated, this, &HistoryFlow::record);
    connect(&session, &Session::historySearched, this, [this](const HistoryReport &result) {
        report = UiModels::historyReport(result);
        report["time"] = QDateTime::currentDateTime();
        emit callChanged();
    });
}

std::shared_ptr<HistoryReader> HistoryFlow::reader() const
{
    return store;
}

std::pair<QString, QString> HistoryFlow::languages() const
{
    const auto &current = config.current();
    if (!catalog.offline(current))
        return {current.sourceLanguage, current.language};
    return {UiModels::offlineLanguage(current.offlineModel.section('_', 0, 0)),
            UiModels::offlineLanguage(current.offlineModel.section('_', 1))};
}

void HistoryFlow::record(const QString &source, const QString &translation)
{
    if (!config.current().history.limit || source.isEmpty())
        return;
    const auto [from, target] = languages();
    if (!store->record(source, translation, from, target))
        Log::write(Log::Warning, "history.write_failed");
    emit changed();
}

void HistoryFlow::preview(const QString &query)
{
    const auto generation = ++previewGeneration;
    const auto phrase = query.simplified();
    if (phrase.isEmpty() || phrase.size() > 256)
        return;
    const auto target = languages().second;
    auto *worker = new QFutureWatcher<HistoryRanking::Matches>(this);
    connect(worker, &QFutureWatcherBase::finished, this, [this, worker, generation, phrase, target] {
        worker->deleteLater();
        if (generation == previewGeneration)
            emit previewReady(UiModels::historyReport({{}, phrase, target, worker->result().local}));
    });
    // Read on the SQLite owner's thread; the worker only ranks a snapshot.
    worker->setFuture(QtConcurrent::run(HistoryRanking::match, store->entries(target), phrase));
}

QVariantMap HistoryFlow::settings() const
{
    const auto &policy = config.current().history;
    return {{"limit", policy.limit}, {"maximum", HistoryPolicy::maximum}, {"eviction", policy.eviction},
            {"allowModel", policy.allowModel}, {"available", store->available()}};
}

QVariantList HistoryFlow::entries() const
{
    using namespace Qt::StringLiterals;
    const auto entries = store->entries();
    QVariantList rows;
    rows.reserve(entries.size());
    for (const auto &entry : entries)
        rows.append(QVariantMap{{u"id"_s, entry.id}, {u"source"_s, entry.source}, {u"translation"_s, entry.translation},
                                {u"from"_s, entry.from}, {u"target"_s, entry.target},
                                {u"rating"_s, entry.rating}, {u"edited"_s, entry.edited},
                                {u"time"_s, QDateTime::fromMSecsSinceEpoch(entry.timestamp)}});
    return rows;
}

QVariantMap HistoryFlow::latest() const
{
    const auto entry = store->latest();
    if (!entry)
        return {};
    return {{"source", entry->source}, {"translation", entry->translation}};
}

void HistoryFlow::invalidateSearch()
{
    ++previewGeneration;
    report.clear();
    emit callChanged();
}

bool HistoryFlow::configure(int limit, const QString &eviction, bool allowModel)
{
    if (!config.setHistory(limit, eviction, allowModel))
        return false;
    invalidateSearch();
    const bool ok = store->configure(config.current().history);
    emit changed();
    return ok;
}

bool HistoryFlow::read(qint64 id)
{
    return store->touch({id});
}

bool HistoryFlow::afterChange(bool saved)
{
    if (saved) {
        invalidateSearch();
        emit changed();
    }
    return saved;
}

bool HistoryFlow::update(qint64 id, const QString &source, const QString &translation, int rating)
{
    return afterChange(store->update(id, source, translation, rating));
}

bool HistoryFlow::remove(qint64 id)
{
    return afterChange(store->remove(id));
}

bool HistoryFlow::clear()
{
    return afterChange(store->clear());
}
