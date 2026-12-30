#include "credentials.h"
#include "core/log.h"
#include "core/ports/apicatalog.h"
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QtConcurrentRun>

Credentials::Credentials(const ApiCatalog &catalog, std::shared_ptr<CredentialStore> vault)
    : vault(std::move(vault))
{
    for (const auto &info : catalog.services)
        if (!info.keyEnv.isEmpty())
            environment.insert(info.keyEnv, qEnvironmentVariable(qPrintable(info.keyEnv)));
    environment.insert(VectorConfig::keyEnv, qEnvironmentVariable(qPrintable(VectorConfig::keyEnv)));
}

Credentials::Keys Credentials::initialKeys() const
{
    auto keys = environment;
    for (auto it = keys.begin(); it != keys.end(); ++it)
        it.value() = storedKeys.value(it.key()).toString(it.value());
    return keys;
}

bool Credentials::managed(const QString &name, const QString &value) const
{
    return storedKeys.contains(name) || value != environment.value(name);
}

bool Credentials::stored(const QString &name, const QString &value) const
{
    return storedKeys.value(name).toString() == value;
}

void Credentials::setBusy(bool busy)
{
    working = busy;
    emit busyChanged();
}

void Credentials::load(std::function<void()> finished)
{
    if (!needsLoad() || busy())
        return;
    Log::write(Log::Debug, "keyring.read_started");
    QElapsedTimer timer;
    timer.start();
    setBusy(true);
    auto *reader = new QFutureWatcher<std::optional<QByteArray>>(this);
    connect(reader, &QFutureWatcherBase::finished, this, [this, reader, finished, timer] {
        reader->deleteLater();
        const auto data = reader->result();
        const auto json = data && !data->isEmpty() ? QJsonDocument::fromJson(*data) : QJsonDocument{};
        if (!data || (!data->isEmpty() && !json.isObject())) {
            Log::write(Log::Warning, "keyring.read_failed", {{"reason", data ? "invalid_data" : "unavailable"},
                       {"elapsed_ms", timer.elapsed()}});
            vault.reset();
        } else {
            Log::write(Log::Debug, "keyring.read_finished", {{"elapsed_ms", timer.elapsed()}});
            storedKeys = json.object();
        }
        loaded = true;
        emit keysLoaded();
        setBusy(false);
        finished();
    });
    reader->setFuture(QtConcurrent::run([store = vault] { return store->read(); }));
}

Credentials::Changes Credentials::Changes::fromForm(const QVariantMap &values)
{
    Changes changes;
    const auto keys = values.value("keys").toMap();
    for (auto it = keys.cbegin(); it != keys.cend(); ++it)
        changes.supplied.insert(it.key(), it->toString().trimmed());
    changes.removed = values.value("removeKeys").toStringList();
    if (values.contains("remember"))
        changes.remember = values.value("remember").toBool();
    return changes;
}

void Credentials::update(Keys keys, const Changes &changes, std::function<void(Result)> finished)
{
    const bool remember = changes.remember.value_or(available());
    auto updated = storedKeys;
    for (auto it = keys.begin(); it != keys.end(); ++it) {
        const auto key = changes.supplied.value(it.key());
        if (changes.removed.contains(it.key())) {
            it.value() = environment.value(it.key());
            updated.remove(it.key());
        } else if (!key.isEmpty()) {
            if (key.contains('\r') || key.contains('\n')) {
                Log::write(Log::Warning, "settings.invalid_key", {{"reason", "line_break"}});
                return finished(tl::make_unexpected(qtTrId("error.key")));
            }
            it.value() = key;
            if (remember)
                updated.insert(it.key(), key);
        }
    }
    if (updated == storedKeys)
        return finished(keys);
    if (!vault) {
        Log::write(Log::Warning, "keyring.unavailable");
        return finished(tl::make_unexpected(qtTrId("settings.storeError")));
    }

    Log::write(Log::Debug, "keyring.write_started");
    QElapsedTimer timer;
    timer.start();
    setBusy(true);
    auto *writer = new QFutureWatcher<bool>(this);
    connect(writer, &QFutureWatcherBase::finished, this, [this, writer, keys, updated, finished, timer] {
        writer->deleteLater();
        setBusy(false);
        if (!writer->result()) {
            Log::write(Log::Error, "keyring.write_failed", {{"elapsed_ms", timer.elapsed()}});
            return finished(tl::make_unexpected(qtTrId("settings.storeError")));
        }
        Log::write(Log::Debug, "keyring.write_finished", {{"elapsed_ms", timer.elapsed()}});
        storedKeys = updated;
        finished(keys);
    });
    writer->setFuture(QtConcurrent::run([store = vault, updated] {
        return store->write(updated.isEmpty() ? QByteArray{} : QJsonDocument(updated).toJson(QJsonDocument::Compact));
    }));
}
