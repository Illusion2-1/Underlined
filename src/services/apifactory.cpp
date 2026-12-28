#include "apifactory.h"
#include "core/log.h"

namespace {
bool registrationFailed(const char *kind, const ApiInfo &info, bool hasAdapter)
{
    const char *reason = info.id.isEmpty() ? "missing_id" : !hasAdapter ? "missing_adapter" : "duplicate_id";
    Log::write(Log::Error, "service.registration_failed", {{"kind", kind}, {"reason", reason}});
    return false;
}
}

bool ApiFactory::addTranslation(ApiInfo info, TranslationAdapter adapter)
{
    if (info.id.isEmpty() || !adapter || translations.contains(info.id))
        return registrationFailed("translation", info, bool(adapter));
    const auto build = [adapter](const Lookup &q, const QString &key, const QUrl &baseUrl) {
        return adapter({q.text, q.settings.language, key, baseUrl, q.settings.offlineModel, q.glossary.matches});
    };
    translations.insert(info.id, {info.keyEnv, info.defaultBaseUrl, build});
    available.translations.append(info);
    return true;
}

bool ApiFactory::addInference(ApiInfo info, InferenceAdapter adapter)
{
    if (info.id.isEmpty() || !adapter || translations.contains(info.id) || dictionaries.contains(info.id))
        return registrationFailed("inference", info, bool(adapter));
    const auto build = [adapter](const Lookup &q, const QString &key, const QUrl &baseUrl) {
        const auto &settings = q.settings;
        if (q.resolution) {
            const auto &term = *q.resolution;
            return adapter({q.text, settings.language, term.model.isEmpty() ? settings.model : term.model,
                            key, InferenceTask::Glossary, baseUrl, {}, {}, term});
        }
        const auto task = q.view == View::Dictionary ? InferenceTask::Dictionary
                        : q.wantsBoth() ? InferenceTask::Both : InferenceTask::Translation;
        const auto effort = task == InferenceTask::Dictionary ? QString{}
            : settings.reasoningEfforts.value(settings.translator);
        return adapter({q.text, settings.language, settings.model, key, task, baseUrl, effort, q.glossary});
    };
    Entry entry{info.keyEnv, info.defaultBaseUrl, build};
    translations.insert(info.id, entry);
    dictionaries.insert(info.id, entry);
    available.translations.append(info);
    available.dictionaries.append(info);
    available.inferenceIds.append(info.id);
    return true;
}

bool ApiFactory::addDictionary(ApiInfo info, DictionaryAdapter adapter)
{
    if (info.id.isEmpty() || !adapter || dictionaries.contains(info.id))
        return registrationFailed("dictionary", info, bool(adapter));
    const auto build = [adapter](const Lookup &q, const QString &key, const QUrl &) {
        return adapter({q.text, key});
    };
    dictionaries.insert(info.id, {info.keyEnv, {}, build});
    available.dictionaries.append(info);
    return true;
}

CreatedRequest ApiFactory::create(const Lookup &query) const
{
    const bool translating = query.view == View::Translation;
    if (!translating && query.settings.offline()) {
        Log::write(Log::Warning, "service.offline_dictionary_rejected");
        return tl::make_unexpected(qtTrId("offline.noDictionary"));
    }
    const auto &entries = translating ? translations : dictionaries;
    const auto &id = translating ? query.settings.translator : query.settings.dictionary;
    if (query.resolution && (!translating || query.resolution->contexts.isEmpty() || !available.inferenceIds.contains(id)))
        return tl::make_unexpected(qtTrId("error.service"));
    const auto it = entries.constFind(id);
    if (it == entries.cend()) {
        Log::write(Log::Warning, "service.unknown");
        return tl::make_unexpected(qtTrId("error.service"));
    }
    QUrl baseUrl;
    bool customEndpoint = false;
    if (!it->defaultBaseUrl.isEmpty()) {
        const auto custom = query.settings.baseUrls.value(id).trimmed();
        customEndpoint = !custom.isEmpty();
        baseUrl = parseBaseUrl(customEndpoint ? custom : it->defaultBaseUrl);
        if (!baseUrl.isValid()) {
            Log::write(Log::Warning, "service.invalid_url", {{"service", id}});
            return tl::make_unexpected(qtTrId("error.baseUrl"));
        }
    }
    Log::write(Log::Debug, "service.endpoint", {{"service", id}, {"custom", customEndpoint}});
    return it->build(query, query.settings.apiKeys.value(it->keyEnv), baseUrl);
}
