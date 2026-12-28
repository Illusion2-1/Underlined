#include "settings.h"
#include "storage/appsettings.h"
#include "core/log.h"
#include <algorithm>

namespace {
void updatePolicy(TranslationPolicy &policy, const QVariantMap &values)
{
    const auto strategy = values.value("glossaryStrategy").toString();
    const auto tolerance = values.value("sourceTolerance").toString();
    if (TranslationPolicy::strategies.contains(strategy))
        policy.strategy = strategy;
    if (TranslationPolicy::tolerances.contains(tolerance))
        policy.sourceTolerance = tolerance;
    policy.sequentialThinking = values.value("sequentialThinking", policy.sequentialThinking).toBool();
    policy.loopConfirm = values.value("loopConfirm", policy.loopConfirm).toBool();
}
}

UserSettings::UserSettings(const ApiCatalog &catalog, const QHash<QString, QString> &keys)
    : catalog(catalog)
{
    AppSettings store;
    preferredLogLevel = store.logLevel();
    languages.select(store.value("uiLanguage").toString());
    current.apiKeys = keys;
    for (const auto &info : catalog.services)
        if (!info.defaultBaseUrl.isEmpty())
            current.baseUrls.insert(info.id, store.value("baseUrls/" + info.id).toString());

    // Older installations used a combo-box index and a dictionary checkbox.
    const QStringList legacy{"openai-responses", "deepl-free", "deepl-pro"};
    const bool onlyDeepL = current.apiKeys.value("OPENAI_API_KEY").isEmpty()
                        && !current.apiKeys.value("DEEPL_AUTH_KEY").isEmpty();
    const auto previous = store.value("translator", onlyDeepL ? 1 : 0).toInt();
    current.translator = store.value("translationId", legacy.value(previous, legacy.first())).toString();
    const auto oldDictionary = store.value("english", false).toBool() ? "free-dictionary" : "openai-responses";
    current.dictionary = store.value("dictionaryId", oldDictionary).toString();
    current.model = store.value("model", current.model).toString();
    updatePolicy(current.translationPolicy, {{"glossaryStrategy", store.value("glossaryStrategy")},
        {"sourceTolerance", store.value("sourceTolerance")}, {"sequentialThinking", store.value("sequentialThinking")},
        {"loopConfirm", store.value("loopConfirm")}});
    for (const auto &service : catalog.services) {
        if (!service.capabilities.testFlag(Capability::ReasoningEffort))
            continue;
        const auto &id = service.id;
        const auto effort = store.value("reasoningEffort/" + id).toString();
        if (Settings::effortLevels.contains(effort))
            current.reasoningEfforts.insert(id, effort);
    }
    current.offlineModel = store.value("offlineModel", current.offlineModel).toString();
    current.closeOnClickOutside = store.value("closeOnClickOutside", current.closeOnClickOutside).toBool();
    current.language = languages.supportedId("targets", store.value("language").toString());
    current.ocrLanguages = languages.supportedId("ocr", store.value("ocr").toString());
    Log::write(Log::Info, "settings.loaded", logFields());
}

QJsonObject UserSettings::logFields() const
{
    // Only report identifiers confirmed by the service and language catalogs.
    const auto registered = [this](View view, const QString &id) {
        return catalog.find(view, id) ? id : QStringLiteral("unknown");
    };
    QJsonObject fields{{"offline", catalog.offline(current)}, {"ui_language", languages.uiLanguage()},
                       {"translator", registered(View::Translation, current.translator)}};
    if (!catalog.offline(current)) {
        fields["dictionary"] = registered(View::Dictionary, current.dictionary);
        fields["target"] = current.language;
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

bool UserSettings::usesApiKey(const Settings &values) const
{
    if (catalog.offline(values))
        return false;
    const auto *translator = catalog.find(View::Translation, values.translator);
    const auto *dictionary = catalog.find(View::Dictionary, values.dictionary);
    return (translator && !translator->keyEnv.isEmpty()) || (dictionary && !dictionary->keyEnv.isEmpty());
}

tl::expected<Settings, QString> UserSettings::edited(const QVariantMap &values, const OfflineModels *models) const
{
    auto next = current;
    const auto urls = values.value("baseUrls").toMap();
    for (const auto &service : catalog.services) {
        if (service.defaultBaseUrl.isEmpty() || !urls.contains(service.id))
            continue;
        const auto url = urls.value(service.id).toString().trimmed();
        if (!url.isEmpty() && !parseBaseUrl(url).isValid()) {
            Log::write(Log::Warning, "settings.invalid_url", {{"service", service.id}});
            return tl::make_unexpected(qtTrId("settings.urlError").arg(service.label));
        }
        next.baseUrls.insert(service.id, url);
    }

    next.translator = values.value("translationId", current.translator).toString();
    if (catalog.offline(next) && models) {
        const auto id = values.value("offlineModel", current.offlineModel).toString();
        const auto pairs = models->pairs();
        if (std::none_of(pairs.cbegin(), pairs.cend(), [&](const auto &pair) { return pair.id() == id; })) {
            Log::write(Log::Warning, "settings.invalid_offline_pair");
            return tl::make_unexpected(qtTrId("offline.missing"));
        }
        next.offlineModel = id;
    }
    next.dictionary = values.value("dictionaryId", current.dictionary).toString();
    next.model = values.value("model", current.model).toString();
    updatePolicy(next.translationPolicy, values);
    if (values.contains("reasoningEffort")
        && catalog.capabilities(View::Translation, next.translator).testFlag(Capability::ReasoningEffort)) {
        const auto effort = values.value("reasoningEffort").toString();
        if (Settings::effortLevels.contains(effort))
            next.reasoningEfforts.insert(next.translator, effort);
        else
            next.reasoningEfforts.remove(next.translator);
    }
    next.language = languages.supportedId("targets", values.value("language", current.language).toString());
    next.ocrLanguages = languages.supportedId("ocr", values.value("ocr", current.ocrLanguages).toString());
    next.closeOnClickOutside = values.value("closeOnClickOutside", current.closeOnClickOutside).toBool();
    return next;
}

QString UserSettings::save()
{
    AppSettings store;
    store.setValue("uiLanguage", languages.uiLanguage());
    store.setValue("translationId", current.translator);
    store.setValue("dictionaryId", current.dictionary);
    store.setValue("language", current.language);
    store.setValue("ocr", current.ocrLanguages);
    store.setValue("model", current.model);
    store.setValue("glossaryStrategy", current.translationPolicy.strategy);
    store.setValue("sourceTolerance", current.translationPolicy.sourceTolerance);
    store.setValue("sequentialThinking", current.translationPolicy.sequentialThinking);
    store.setValue("loopConfirm", current.translationPolicy.loopConfirm);
    for (const auto &service : catalog.services) {
        if (!service.capabilities.testFlag(Capability::ReasoningEffort))
            continue;
        const auto &id = service.id;
        const auto key = "reasoningEffort/" + id;
        if (current.reasoningEfforts.contains(id))
            store.setValue(key, current.reasoningEfforts.value(id));
        else
            store.remove(key);
    }
    store.setValue("offlineModel", current.offlineModel);
    store.setValue("closeOnClickOutside", current.closeOnClickOutside);
    for (auto it = current.baseUrls.cbegin(); it != current.baseUrls.cend(); ++it) {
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
