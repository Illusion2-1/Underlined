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
        return adapter({q.text, q.settings.language, key, baseUrl, q.settings.offlineModel, q.glossary.matches,
                        q.settings.sourceLanguage});
    };
    translations.insert(info.id, {info.keyEnv, info.defaultBaseUrl, build});
    info.capabilities = Capability::Translation;
    if (info.offline)
        info.capabilities |= Capability::Offline;
    available.services.append(info);
    return true;
}

bool ApiFactory::addInference(ApiInfo info, InferenceAdapter adapter, Capabilities features)
{
    const bool translates = features.testFlag(Capability::Translation);
    const bool defines = features.testFlag(Capability::Dictionary);
    if (info.id.isEmpty() || !adapter || (translates && translations.contains(info.id))
        || (defines && dictionaries.contains(info.id)))
        return registrationFailed("inference", info, bool(adapter));
    if ((!translates && !defines) || features.testFlag(Capability::Offline) || info.offline
        || (features.testFlag(Capability::CombinedLookup) && !(translates && defines))
        || (!translates && (features & (Capability::GlossaryDiscovery | Capability::GlossaryResolution
                                       | Capability::ReasoningEffort | Capability::ImageInput)))) {
        Log::write(Log::Error, "service.registration_failed", {{"kind", "inference"}, {"reason", "invalid_capabilities"}});
        return false;
    }
    info.capabilities = features | Capability::Inference;
    const auto build = [adapter, features, id = info.id, fallback = info.defaultModel](
                           const Lookup &q, const QString &key, const QUrl &baseUrl) {
        const auto &settings = q.settings;
        const auto model = settings.modelFor(id, fallback);
        if (q.resolution) {
            auto term = *q.resolution;
            if (!features.testFlag(Capability::ReasoningEffort)
                || !Settings::effortLevels.contains(term.reasoningEffort))
                term.reasoningEffort.clear();
            return adapter({q.text, settings.language, term.model.isEmpty() ? model : term.model,
                            key, InferenceTask::Glossary, baseUrl, term.reasoningEffort, {}, term});
        }
        const bool translating = q.view == View::Translation;
        const auto task = !translating ? InferenceTask::Dictionary
                        : q.wantsBoth(features) ? InferenceTask::Both : InferenceTask::Translation;
        const auto effort = translating && features.testFlag(Capability::ReasoningEffort)
            ? settings.reasoningEfforts.value(settings.translator) : QString{};
        const auto glossary = translating && features.testFlag(Capability::GlossaryDiscovery)
            ? q.glossary : Terminology{};
        InferenceInput input{q.text, settings.language, model, key, task, baseUrl, effort, glossary, {}, q.jpeg,
                             translating ? settings.translationPolicy : TranslationPolicy{}, settings.sourceLanguage};
        const auto &history = settings.history;
        if (translating && q.history && history.allowModel && history.limit > 0 && q.jpeg.isEmpty()) {
            input.history = q.history;
            input.vectorApi = VectorApi::fromSettings(settings);
        }
        return adapter(input);
    };
    Entry entry{info.keyEnv, info.defaultBaseUrl, build};
    if (translates)
        translations.insert(info.id, entry);
    if (defines)
        dictionaries.insert(info.id, entry);
    available.services.append(info);
    return true;
}

bool ApiFactory::addDictionary(ApiInfo info, DictionaryAdapter adapter)
{
    if (info.id.isEmpty() || !adapter || dictionaries.contains(info.id))
        return registrationFailed("dictionary", info, bool(adapter));
    const auto build = [adapter](const Lookup &q, const QString &key, const QUrl &) {
        return adapter({q.text, key});
    };
    info.capabilities = Capability::Dictionary;
    dictionaries.insert(info.id, {info.keyEnv, {}, build});
    available.services.append(info);
    return true;
}

CreatedRequest ApiFactory::create(const Lookup &query) const
{
    const bool translating = query.view == View::Translation;
    if (!translating && available.offline(query.settings)) {
        Log::write(Log::Warning, "service.offline_dictionary_rejected");
        return tl::make_unexpected(qtTrId("offline.noDictionary"));
    }
    const auto &entries = translating ? translations : dictionaries;
    const auto &id = translating ? query.settings.translator : query.settings.dictionary;
    if (!query.jpeg.isEmpty() && (!translating || query.resolution || query.glossary.enabled || !query.text.isEmpty()
                                  || !translationCapabilities(id).testFlag(Capability::ImageInput)))
        return tl::make_unexpected(qtTrId("error.service"));
    if (query.resolution && (!translating || query.resolution->contexts.isEmpty()
                             || !translationCapabilities(id).testFlag(Capability::GlossaryResolution)))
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
