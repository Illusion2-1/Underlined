#include "settings.h"
#include "storage/appsettings.h"
#include "core/domain/textpreprocessor.h"
#include "core/log.h"

namespace {
QString modelKey(const QString &id)
{
    // Keep the original Responses setting readable by older installations.
    return id == "openai-responses" ? QStringLiteral("model") : "models/" + id;
}

void updatePolicy(TranslationPolicy &policy, const SettingsPatch &patch)
{
    if (patch.glossaryStrategy && TranslationPolicy::strategies.contains(*patch.glossaryStrategy))
        policy.strategy = *patch.glossaryStrategy;
    if (patch.sourceTolerance && TranslationPolicy::tolerances.contains(*patch.sourceTolerance))
        policy.sourceTolerance = *patch.sourceTolerance;
    policy.sequentialThinking = patch.sequentialThinking.value_or(policy.sequentialThinking);
    policy.loopConfirm = patch.loopConfirm.value_or(policy.loopConfirm);
}
}

UserSettings::UserSettings(const ApiCatalog &catalog, const QHash<QString, QString> &keys)
    : catalog(catalog)
{
    AppSettings store;
    preferredLogLevel = store.logLevel();
    active.preprocessingScript = store.value("preprocessingScript").toString();
    languageCatalog.select(store.value("uiLanguage").toString());
    active.apiKeys = keys;
    for (const auto &info : catalog.services)
        if (!info.defaultBaseUrl.isEmpty())
            active.baseUrls.insert(info.id, store.value("baseUrls/" + info.id).toString());

    // Older installations used a combo-box index and a dictionary checkbox.
    const QStringList legacy{"openai-responses", "deepl-free", "deepl-pro"};
    const bool onlyDeepL = active.apiKeys.value("OPENAI_API_KEY").isEmpty()
                        && !active.apiKeys.value("DEEPL_AUTH_KEY").isEmpty();
    const auto previous = store.value("translator", onlyDeepL ? 1 : 0).toInt();
    active.translator = store.value("translationId", legacy.value(previous, legacy.first())).toString();
    const auto oldDictionary = store.value("english", false).toBool() ? "free-dictionary" : "openai-responses";
    active.dictionary = store.value("dictionaryId", oldDictionary).toString();
    auto &history = active.history;
    bool ok;
    const auto limit = store.value("history/limit").toInt(&ok);
    if (ok && limit >= 0 && limit <= HistoryPolicy::maximum)
        history.limit = limit;
    const auto eviction = store.value("history/eviction").toString();
    if (HistoryPolicy::policies.contains(eviction))
        history.eviction = eviction;
    history.allowModel = store.value("history/allowModel").toBool();

    auto &vector = active.vector;
    vector.baseUrl = store.value("vector/baseUrl").toString().trimmed();
    vector.embeddingModel = store.value("vector/embeddingModel",
                                        store.value("history/embeddingModel")).toString().trimmed();
    vector.rerankModel = store.value("vector/rerankModel", store.value("history/rerankModel")).toString().trimmed();

    SettingsPatch policy;
    policy.glossaryStrategy = store.value("glossaryStrategy").toString();
    policy.sourceTolerance = store.value("sourceTolerance").toString();
    policy.sequentialThinking = store.value("sequentialThinking").toBool();
    policy.loopConfirm = store.value("loopConfirm").toBool();
    updatePolicy(active.translationPolicy, policy);
    for (const auto &service : catalog.services) {
        if (service.usesModel())
            active.models.insert(service.id, store.value(modelKey(service.id), service.defaultModel).toString());
        if (!service.capabilities.testFlag(Capability::ReasoningEffort))
            continue;
        const auto &id = service.id;
        const auto effort = store.value("reasoningEffort/" + id).toString();
        if (Settings::effortLevels.contains(effort))
            active.reasoningEfforts.insert(id, effort);
    }
    active.offlineModel = store.value("offlineModel", active.offlineModel).toString();
    active.closeOnClickOutside = store.value("closeOnClickOutside", active.closeOnClickOutside).toBool();
    active.sourceLanguage = languageCatalog.supportedId("sources", store.value("sourceLanguage").toString());
    active.language = languageCatalog.supportedId("targets", store.value("language").toString());
    active.ocrLanguages = languageCatalog.supportedId("ocr", store.value("ocr").toString());
    Log::write(Log::Info, "settings.loaded", logFields());
}

QJsonObject UserSettings::logFields() const
{
    // Only report identifiers confirmed by the service and language catalogs.
    const auto registered = [this](View view, const QString &id) {
        return catalog.find(view, id) ? id : QStringLiteral("unknown");
    };
    QJsonObject fields{{"offline", catalog.offline(active)}, {"ui_language", languageCatalog.uiLanguage()},
                       {"translator", registered(View::Translation, active.translator)}};
    if (!catalog.offline(active)) {
        fields["dictionary"] = registered(View::Dictionary, active.dictionary);
        fields["source"] = active.sourceLanguage;
        fields["target"] = active.language;
    }
    return fields;
}

bool UserSettings::setLogLevel(const QString &level)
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
    Log::write(Log::Info, "settings.log_level_saved", {{"preferred", level}, {"overridden", !Log::levelOverride().isEmpty()}});
    return true;
}

QString UserSettings::setPreprocessingScript(const QString &script)
{
    const auto program = TextPreprocessor::parse(script);
    if (!program)
        return program.error();
    AppSettings store;
    store.setValue("preprocessingScript", script);
    store.sync();
    if (store.status() != QSettings::NoError)
        return qtTrId("preprocess.saveFailed");
    active.preprocessingScript = script;
    return {};
}

bool UserSettings::setHistory(int limit, const QString &eviction, bool allowModel)
{
    const HistoryPolicy policy{limit, eviction, allowModel};
    if (!policy.valid())
        return false;
    AppSettings store;
    store.setValue("history/limit", limit);
    store.setValue("history/eviction", eviction);
    store.setValue("history/allowModel", allowModel);
    store.sync();
    if (store.status() != QSettings::NoError)
        return false;
    active.history = policy;
    return true;
}

bool UserSettings::usesApiKey(const Settings &values) const
{
    if (!values.vector.baseUrl.isEmpty())
        return true;
    if (catalog.offline(values))
        return false;
    const auto *translator = catalog.find(View::Translation, values.translator);
    const auto *dictionary = catalog.find(View::Dictionary, values.dictionary);
    return (translator && !translator->keyEnv.isEmpty()) || (dictionary && !dictionary->keyEnv.isEmpty());
}

tl::expected<Settings, QString> UserSettings::edited(const SettingsPatch &patch, const OfflineModels *models) const
{
    auto next = active;
    for (const auto &service : catalog.services) {
        if (service.defaultBaseUrl.isEmpty() || !patch.baseUrls.contains(service.id))
            continue;
        const auto url = patch.baseUrls.value(service.id);
        if (!url.isEmpty() && !parseBaseUrl(url).isValid()) {
            Log::write(Log::Warning, "settings.invalid_url", {{"service", service.id}});
            return tl::make_unexpected(qtTrId("settings.urlError").arg(service.label));
        }
        next.baseUrls.insert(service.id, url);
    }

    next.translator = patch.translationId.value_or(active.translator);
    if (catalog.offline(next) && models) {
        const auto id = patch.offlineModel.value_or(active.offlineModel);
        if (!supportsOfflinePair(*models, id)) {
            Log::write(Log::Warning, "settings.invalid_offline_pair");
            return tl::make_unexpected(qtTrId("offline.missing"));
        }
        next.offlineModel = id;
    }
    next.dictionary = patch.dictionaryId.value_or(active.dictionary);
    // A single model in a link or quick patch applies to the first keyed inference service.
    const auto primary = next.models.contains(next.translator) ? next.translator : next.dictionary;
    if (patch.model && next.models.contains(primary) && !catalog.offline(next))
        next.models[primary] = patch.model->trimmed();
    for (auto it = patch.models.cbegin(); it != patch.models.cend(); ++it)
        if (next.models.contains(it.key()) && (it.key() == next.translator || it.key() == next.dictionary))
            next.models[it.key()] = it.value();
    if (patch.vectorBaseUrl) {
        next.vector.baseUrl = patch.vectorBaseUrl->trimmed();
        if (!next.vector.baseUrl.isEmpty() && !parseBaseUrl(next.vector.baseUrl).isValid())
            return tl::make_unexpected(qtTrId("settings.urlError").arg(qtTrId("vector.service")));
    }
    next.vector.embeddingModel = patch.embeddingModel.value_or(active.vector.embeddingModel).trimmed();
    next.vector.rerankModel = patch.rerankModel.value_or(active.vector.rerankModel).trimmed();
    updatePolicy(next.translationPolicy, patch);
    if (patch.reasoningEffort
        && catalog.capabilities(View::Translation, next.translator).testFlag(Capability::ReasoningEffort)) {
        const auto &effort = *patch.reasoningEffort;
        if (Settings::effortLevels.contains(effort))
            next.reasoningEfforts.insert(next.translator, effort);
        else
            next.reasoningEfforts.remove(next.translator);
    }
    next.sourceLanguage = languageCatalog.supportedId("sources", patch.sourceLanguage.value_or(active.sourceLanguage));
    next.language = languageCatalog.supportedId("targets", patch.language.value_or(active.language));
    next.ocrLanguages = languageCatalog.supportedId("ocr", patch.ocr.value_or(active.ocrLanguages));
    next.closeOnClickOutside = patch.closeOnClickOutside.value_or(active.closeOnClickOutside);
    return next;
}

bool UserSettings::setupNeeded() const
{
    AppSettings store;
    return !store.contains("translationId") && !store.contains("translator") && !store.value("setupSkipped").toBool();
}

bool UserSettings::skipSetup() const
{
    AppSettings store;
    store.setValue("setupSkipped", true);
    store.sync();
    return store.status() == QSettings::NoError;
}

QString UserSettings::save()
{
    AppSettings store;
    store.setValue("uiLanguage", languageCatalog.uiLanguage());
    store.setValue("translationId", active.translator);
    store.setValue("dictionaryId", active.dictionary);
    store.setValue("sourceLanguage", active.sourceLanguage);
    store.setValue("language", active.language);
    store.setValue("ocr", active.ocrLanguages);
    for (auto it = active.models.cbegin(); it != active.models.cend(); ++it)
        store.setValue(modelKey(it.key()), it.value());
    store.setValue("vector/baseUrl", active.vector.baseUrl);
    store.setValue("vector/embeddingModel", active.vector.embeddingModel);
    store.setValue("vector/rerankModel", active.vector.rerankModel);
    store.setValue("glossaryStrategy", active.translationPolicy.strategy);
    store.setValue("sourceTolerance", active.translationPolicy.sourceTolerance);
    store.setValue("sequentialThinking", active.translationPolicy.sequentialThinking);
    store.setValue("loopConfirm", active.translationPolicy.loopConfirm);
    for (const auto &service : catalog.services) {
        if (!service.capabilities.testFlag(Capability::ReasoningEffort))
            continue;
        const auto &id = service.id;
        const auto key = "reasoningEffort/" + id;
        if (active.reasoningEfforts.contains(id))
            store.setValue(key, active.reasoningEfforts.value(id));
        else
            store.remove(key);
    }
    store.setValue("offlineModel", active.offlineModel);
    store.setValue("closeOnClickOutside", active.closeOnClickOutside);
    for (auto it = active.baseUrls.cbegin(); it != active.baseUrls.cend(); ++it) {
        const auto key = "baseUrls/" + it.key();
        if (it.value().isEmpty())
            store.remove(key);
        else
            store.setValue(key, it.value());
    }
    emit changed();
    store.sync();
    if (store.status() != QSettings::NoError) {
        Log::write(Log::Error, "settings.write_failed", {{"status", int(store.status())}});
        return qtTrId("settings.writeError");
    }
    Log::write(Log::Info, "settings.saved", logFields());
    return {};
}
