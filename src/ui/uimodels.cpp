#include "uimodels.h"
#include "credentials.h"
#include "languages.h"
#include "core/application/glossaryservice.h"
#include "core/domain/historyranking.h"
#include "core/ports/apicatalog.h"
#include "storage/appsettings.h"
#include <QDir>
#include <QSet>

namespace UiModels {
QVariantMap historyReport(const HistoryReport &report)
{
    QVariantList examples;
    for (const auto &hit : report.examples)
        examples.append(QVariantMap{{"source", hit.source}, {"translation", hit.translation},
                                    {"rating", hit.rating}, {"edited", hit.edited}, {"truncated", hit.truncated},
                                    {"cosine", hit.cosine}, {"keyword", hit.keyword}, {"rrf", hit.rrf}});
    return {{"tool", report.tool}, {"query", report.query}, {"target", report.target},
            {"fallback", report.fallback}, {"examples", examples}};
}

QVariantList dictionary(const QList<DictionaryEntry> &entries)
{
    QVariantList words;
    for (const auto &entry : entries) {
        QVariantList senses;
        for (const auto &sense : entry.senses) {
            senses.append(QVariantMap{{"partOfSpeech", sense.partOfSpeech},
                                     {"definition", sense.definition},
                                     {"example", sense.example},
                                     {"exampleTranslation", sense.exampleTranslation}});
        }
        words.append(QVariantMap{{"term", entry.term}, {"pronunciation", entry.pronunciation},
                                 {"senses", senses}, {"collocations", entry.collocations}});
    }
    return words;
}

QVariantMap glossary(const GlossaryService &terms, const QString &translator)
{
    using namespace Qt::StringLiterals;
    const auto &data = terms.snapshot();
    const auto &book = data.active;
    QVariantList books;
    for (const auto &item : data.books)
        books.append(QVariantMap{{"id", item.id}, {"name", item.name}});
    QVariantMap current;
    if (book.id) {
        current = {{"id", book.id}, {"name", book.name}, {"description", book.description},
                   {"rules", book.rules}, {"threshold", book.threshold}, {"model", book.models.value(translator)},
                   {"reasoningEffort", book.reasoningEfforts.value(translator, "default")}};
    }
    QVariantList entries;
    entries.reserve(data.entries().size());
    bool hasCandidates = false;
    for (const auto &entry : data.entries()) {
        const auto *effective = data.effective(entry.source);
        QVariantMap row{{u"id"_s, entry.id}, {u"source"_s, entry.source}, {u"translation"_s, effective->translation},
                        {u"automatic"_s, entry.automatic}, {u"contextCount"_s, entry.contextCount}};
        if (!entry.usage.isEmpty())
            row.insert(u"usage"_s, entry.usage.toJson().toVariantMap());
        if (!effective->usage.alternatives.isEmpty()) {
            QStringList translations{effective->translation};
            for (const auto &sense : effective->usage.alternatives)
                translations << sense.translation;
            row.insert(u"translations"_s, translations.join(QStringLiteral(" / ")));
        }
        if (effective != &entry) {
            row.insert(u"inheritedFrom"_s, effective->source);
            row.insert(u"savedTranslation"_s, entry.translation);
        } else if (entry.translation.isEmpty() && entry.contextCount >= book.threshold) {
            hasCandidates = true;
        }
        entries.append(row);
    }
    return {{"books", books}, {"active", book.id}, {"book", current}, {"entries", entries},
            {"hasCandidates", terms.canResolve() && hasCandidates},
            {"language", data.language}, {"discovery", terms.canDiscover()}, {"resolution", terms.canResolve()},
            {"supportsEffort", terms.canSetEffort()}};
}

QString offlineLanguage(const QString &code)
{
    return code == "en" ? QString("EN-US") : code.toUpper();
}

static QVariantList offlinePairs(const OfflineModels *models, const QVariantList &targets)
{
    if (!models)
        return {};
    QVariantList pairs;
    QHash<QString, QString> labels;
    for (const auto &item : targets) {
        const auto target = item.toMap();
        labels.insert(target.value("id").toString(), target.value("label").toString());
    }
    for (const auto &pair : models->pairs()) {
        const auto source = offlineLanguage(pair.source);
        const auto target = offlineLanguage(pair.target);
        pairs.append(QVariantMap{{"id", pair.id()}, {"bytes", pair.bytes},
                                 {"source", source}, {"target", target},
                                 {"label", labels.value(source, source) + " → " + labels.value(target, target)}});
    }
    return pairs;
}

QVariantMap preferences(const Settings &settings, const ApiCatalog &catalog, const Languages &languages,
                        const Credentials &keys, const OfflineModels *models)
{
    QVariantMap baseUrls;
    for (auto it = settings.baseUrls.cbegin(); it != settings.baseUrls.cend(); ++it)
        baseUrls.insert(it.key(), it.value());
    QVariantList efforts{QVariantMap{{"id", "default"}, {"label", qtTrId("effort.default")}}};
    for (const auto &level : Settings::effortLevels)
        efforts.append(QVariantMap{{"id", level}, {"label", qtTrId(qPrintable("effort." + level))}});
    const auto *translator = catalog.find(View::Translation, settings.translator);
    const auto *dictionary = catalog.find(View::Dictionary, settings.dictionary);
    const bool offline = catalog.offline(settings);
    const auto credential = [&](const QString &env, const QString &label) {
        const auto key = settings.apiKeys.value(env);
        return QVariantMap{{"id", env}, {"label", label}, {"ready", !key.isEmpty()},
                           {"managed", keys.managed(env, key)}, {"stored", !key.isEmpty() && keys.stored(env, key)}};
    };
    QVariantList translators, dictionaries, credentials, endpoints, quotaServices;
    QSet<QString> seen;
    for (const auto &service : catalog.services) {
        const auto &env = service.keyEnv;
        const bool ready = service.chatgpt ? service.chatgpt->state()["ready"].toBool()
                                           : env.isEmpty() || !settings.apiKeys.value(env).isEmpty();
        const auto label = languages.translate(nullptr, qPrintable("service." + service.id));
        const QVariantMap option{{"id", service.id}, {"label", label.isEmpty() ? service.label : label},
                                 {"ready", ready}, {"key", env}, {"keyLabel", service.keyLabel},
                                 {"offline", service.capabilities.testFlag(Capability::Offline)},
                                 {"chatgpt", bool(service.chatgpt)},
                                 {"inference", service.capabilities.testFlag(Capability::Inference)},
                                 {"model", settings.modelFor(service.id, service.defaultModel)},
                                 {"imageInput", service.capabilities.testFlag(Capability::ImageInput)},
                                 {"supportsEffort", service.capabilities.testFlag(Capability::ReasoningEffort)},
                                 {"reasoningEffort", settings.reasoningEfforts.value(service.id, "default")},
                                 {"defaultBaseUrl", service.defaultBaseUrl},
                                 {"canRefresh", bool(service.fetchQuota)}};
        if (service.supports(View::Translation))
            translators.append(option);
        if (service.supports(View::Dictionary))
            dictionaries.append(option);
        if (!service.defaultBaseUrl.isEmpty())
            endpoints.append(option);
        if (&service == translator || (&service == dictionary && !offline && service.id != settings.translator
                                        && service.capabilities.testFlag(Capability::Inference)))
            quotaServices.append(option);
        if (!env.isEmpty() && !seen.contains(env)) {
            credentials.append(credential(env, service.keyLabel));
            seen.insert(env);
        }
    }
    const auto targets = languages.options("targets");
    return {{"translators", translators}, {"dictionaries", dictionaries}, {"credentials", credentials},
            {"storeAvailable", keys.available()}, {"baseUrls", baseUrls},
            {"endpoints", endpoints}, {"quotaServices", quotaServices},
            {"translationChatGpt", translator && translator->chatgpt},
            {"dictionaryChatGpt", dictionary && dictionary->chatgpt},
            {"effortLevels", efforts},
            {"glossaryStrategy", settings.translationPolicy.strategy},
            {"sourceTolerance", settings.translationPolicy.sourceTolerance},
            {"sequentialThinking", settings.translationPolicy.sequentialThinking},
            {"loopConfirm", settings.translationPolicy.loopConfirm},
            {"vectorCredential", credential(VectorConfig::keyEnv, qtTrId("vector.service"))},
            {"vectorBaseUrl", settings.vector.baseUrl},
            {"embeddingModel", settings.vector.embeddingModel}, {"rerankModel", settings.vector.rerankModel},
            {"uiLanguages", languages.options("ui")}, {"uiLanguage", languages.uiLanguage()},
            {"sources", languages.options("sources")}, {"sourceLanguage", settings.sourceLanguage},
            {"targets", targets}, {"ocrOptions", languages.options("ocr")},
            {"translationId", settings.translator}, {"dictionaryId", settings.dictionary},
            {"offlineModels", offlinePairs(models, targets)}, {"offlineModel", settings.offlineModel},
            {"closeOnClickOutside", settings.closeOnClickOutside},
            {"offline", offline}, {"configDir", QDir::toNativeSeparators(AppSettings::directory())},
            {"language", settings.language},
            {"model", settings.modelFor(translator && translator->usesModel() ? settings.translator : settings.dictionary)},
            {"ocr", settings.ocrLanguages}};
}

QVariantMap offline(const OfflineModels *models)
{
    QStringList installed;
    if (!models)
        return {};
    for (const auto &pair : models->pairs())
        if (models->installed(pair.id()))
            installed.append(pair.id());
    return {{"installed", installed}, {"active", models->active()},
            {"progress", models->progress()}, {"error", models->error()}};
}
}
