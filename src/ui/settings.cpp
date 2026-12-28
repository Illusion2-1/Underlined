#include "controller.h"
#include "storage/appsettings.h"
#include "core/log.h"
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QtConcurrentRun>
#include <algorithm>

QJsonObject Controller::settingsLogFields() const
{
    // Only report identifiers confirmed by the service and language catalogs.
    const auto registered = [this](View view, const QString &id) {
        return catalog.find(view, id) ? id : QStringLiteral("unknown");
    };
    QJsonObject fields{{"offline", catalog.offline(settings)}, {"ui_language", languages.uiLanguage()},
                       {"translator", registered(View::Translation, settings.translator)}};
    if (!catalog.offline(settings)) {
        fields["dictionary"] = registered(View::Dictionary, settings.dictionary);
        fields["target"] = settings.language;
    }
    return fields;
}

QStringList Controller::logLevels() const
{
    return Log::levels();
}

QString Controller::logLevelOverride() const
{
    return Log::levelOverride();
}

bool Controller::setLogLevel(const QString &level)
{
    if (!Log::levels().contains(level))
        return false;
    AppSettings store;
    store.setValue("logLevel", level);
    store.sync();
    if (store.status() != QSettings::NoError) {
        Log::write(Log::Error, "settings.write_failed", {{"status", int(store.status())}});
        return false;
    }
    preferredLogLevel = level;
    Log::setLevel(level);
    Log::write(Log::Info, "settings.log_level_saved", {{"preferred", level}, {"overridden", !logLevelOverride().isEmpty()}});
    emit logLevelChanged();
    return true;
}

bool Controller::usesApiKey(const Settings &values) const
{
    if (catalog.offline(values))
        return false;
    const auto *translator = catalog.find(View::Translation, values.translator);
    const auto *dictionary = catalog.find(View::Dictionary, values.dictionary);
    return (translator && !translator->keyEnv.isEmpty()) || (dictionary && !dictionary->keyEnv.isEmpty());
}

void Controller::prepareOnline()
{
    if (vault && !keysLoaded && !busy)
        loadKeys();
}

void Controller::loadKeys(const QVariantMap &pending)
{
    Log::write(Log::Debug, "keyring.read_started");
    QElapsedTimer timer;
    timer.start();
    busy = true;
    emit keyringBusyChanged();
    auto *reader = new QFutureWatcher<std::optional<QByteArray>>(this);
    connect(reader, &QFutureWatcherBase::finished, this, [this, reader, pending, timer] {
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
            for (auto it = settings.apiKeys.begin(); it != settings.apiKeys.end(); ++it)
                it.value() = storedKeys.value(it.key()).toString(it.value());
        }
        keysLoaded = true;
        configureGlossary();
        busy = false;
        emit keyringBusyChanged();
        emit settingsChanged();
        if (!pending.isEmpty())
            apply(pending);
    });
    reader->setFuture(QtConcurrent::run([store = vault] { return store->read(); }));
}

void Controller::apply(const QVariantMap &values)
{
    if (busy)
        return;
    auto next = settings;
    const auto urls = values.value("baseUrls").toMap();
    for (const auto &service : catalog.services) {
        if (service.defaultBaseUrl.isEmpty() || !urls.contains(service.id))
            continue;
        const auto url = urls.value(service.id).toString().trimmed();
        if (!url.isEmpty() && !parseBaseUrl(url).isValid()) {
            Log::write(Log::Warning, "settings.invalid_url", {{"service", service.id}});
            return emit saveFinished(qtTrId("settings.urlError").arg(service.label));
        }
        next.baseUrls.insert(service.id, url);
    }

    const auto uiLanguage = values.value("uiLanguage", languages.uiLanguage()).toString();
    next.translator = values.value("translationId", settings.translator).toString();
    if (catalog.offline(next) && models) {
        const auto id = values.value("offlineModel", settings.offlineModel).toString();
        const auto pairs = models->pairs();
        if (std::none_of(pairs.cbegin(), pairs.cend(), [&](const auto &pair) { return pair.id() == id; })) {
            Log::write(Log::Warning, "settings.invalid_offline_pair");
            return emit saveFinished(qtTrId("offline.missing"));
        }
        next.offlineModel = id;
    }
    next.dictionary = values.value("dictionaryId", settings.dictionary).toString();
    next.model = values.value("model", settings.model).toString();
    if (values.contains("reasoningEffort")
        && catalog.capabilities(View::Translation, next.translator).testFlag(Capability::ReasoningEffort)) {
        const auto effort = values.value("reasoningEffort").toString();
        if (Settings::effortLevels.contains(effort))
            next.reasoningEfforts.insert(next.translator, effort);
        else
            next.reasoningEfforts.remove(next.translator);
    }
    next.language = languages.supportedId("targets", values.value("language", settings.language).toString());
    next.ocrLanguages = languages.supportedId("ocr", values.value("ocr", settings.ocrLanguages).toString());
    next.closeOnClickOutside = values.value("closeOnClickOutside", settings.closeOnClickOutside).toBool();

    if (!usesApiKey(next))
        return commit(next, uiLanguage);
    // A programmatic switch can bypass the settings page's prepareOnline().
    if (vault && !keysLoaded)
        return loadKeys(values);

    const auto keys = values.value("keys").toMap();
    const auto remove = values.value("removeKeys").toStringList();
    const bool remember = values.value("remember", bool(vault)).toBool();
    auto updated = storedKeys;
    for (auto it = next.apiKeys.begin(); it != next.apiKeys.end(); ++it) {
        const auto key = keys.value(it.key()).toString().trimmed();
        if (remove.contains(it.key())) {
            it.value() = environment.value(it.key());
            updated.remove(it.key());
        } else if (!key.isEmpty()) {
            if (key.contains('\r') || key.contains('\n')) {
                Log::write(Log::Warning, "settings.invalid_key", {{"reason", "line_break"}});
                return emit saveFinished(qtTrId("error.key"));
            }
            it.value() = key;
            if (remember)
                updated.insert(it.key(), key);
        }
    }
    if (updated == storedKeys)
        return commit(next, uiLanguage);
    if (!vault) {
        Log::write(Log::Warning, "keyring.unavailable");
        return emit saveFinished(qtTrId("settings.storeError"));
    }

    Log::write(Log::Debug, "keyring.write_started");
    QElapsedTimer timer;
    timer.start();
    busy = true;
    emit keyringBusyChanged();
    auto *writer = new QFutureWatcher<bool>(this);
    connect(writer, &QFutureWatcherBase::finished, this, [this, writer, next, uiLanguage, updated, timer] {
        writer->deleteLater();
        busy = false;
        emit keyringBusyChanged();
        if (!writer->result()) {
            Log::write(Log::Error, "keyring.write_failed", {{"elapsed_ms", timer.elapsed()}});
            return emit saveFinished(qtTrId("settings.storeError"));
        }
        Log::write(Log::Debug, "keyring.write_finished", {{"elapsed_ms", timer.elapsed()}});
        storedKeys = updated;
        commit(next, uiLanguage);
    });
    writer->setFuture(QtConcurrent::run([store = vault, updated] {
        return store->write(updated.isEmpty() ? QByteArray{} : QJsonDocument(updated).toJson(QJsonDocument::Compact));
    }));
}

void Controller::commit(const Settings &next, const QString &uiLanguage)
{
    session.dismiss();
    if (models && catalog.offline(settings) && (!catalog.offline(next) || next.offlineModel != settings.offlineModel))
        models->unload();
    if (settings.translator != next.translator || settings.dictionary != next.dictionary ||
        settings.model != next.model || settings.baseUrls != next.baseUrls ||
        settings.apiKeys != next.apiKeys || languages.uiLanguage() != uiLanguage) {
        quotaContext.reset();
        limits.clear();
        emit quotasChanged();
    }
    settings = next;
    if (catalog.usesChatGpt(settings))
        prepareChatGpt();
    languages.select(uiLanguage);
    configureGlossary();
    AppSettings store;
    store.setValue("uiLanguage", languages.uiLanguage());
    store.setValue("translationId", settings.translator);
    store.setValue("dictionaryId", settings.dictionary);
    store.setValue("language", settings.language);
    store.setValue("ocr", settings.ocrLanguages);
    store.setValue("model", settings.model);
    for (const auto &service : catalog.services) {
        if (!service.capabilities.testFlag(Capability::ReasoningEffort))
            continue;
        const auto &id = service.id;
        const auto key = "reasoningEffort/" + id;
        if (settings.reasoningEfforts.contains(id))
            store.setValue(key, settings.reasoningEfforts.value(id));
        else
            store.remove(key);
    }
    store.setValue("offlineModel", settings.offlineModel);
    store.setValue("closeOnClickOutside", settings.closeOnClickOutside);
    for (auto it = settings.baseUrls.cbegin(); it != settings.baseUrls.cend(); ++it) {
        const auto key = "baseUrls/" + it.key();
        if (it.value().isEmpty())
            store.remove(key);
        else
            store.setValue(key, it.value());
    }
    emit settingsChanged();
    emit shortcutsChanged();
    store.sync();
    if (store.status() != QSettings::NoError) {
        Log::write(Log::Error, "settings.write_failed", {{"status", int(store.status())}});
        return emit saveFinished(qtTrId("settings.writeError"));
    }
    Log::write(Log::Info, "settings.saved", settingsLogFields());
    emit saveFinished({});
}
