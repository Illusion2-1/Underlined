#include "presets.h"
#include "languages.h"
#include "settingspatch.h"
#include "core/log.h"
#include "core/ports/apicatalog.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUrlQuery>
#include <algorithm>

namespace {
const QStringList flags{"sequentialThinking", "loopConfirm", "closeOnClickOutside"};

bool clean(const QString &text)
{
    return text.size() <= 2048 && text == text.trimmed()
        && std::all_of(text.cbegin(), text.cend(), [](QChar c) { return c.isPrint(); });
}

QVariantMap draft(QVariantMap values, const ApiCatalog &catalog, const Languages &languages)
{
    // Untrusted presets have a closed schema. Check types before applying
    // the same conversion used by the editable form and quick switches.
    static const QStringList fields{"translationId", "dictionaryId", "sourceLanguage", "language", "ocr", "uiLanguage",
                                    "model", "chatgptModel", "offlineModel", "reasoningEffort",
                                    "glossaryStrategy", "sourceTolerance"};
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (flags.contains(it.key())) {
            if (it->typeId() != QMetaType::Bool)
                return {};
            continue;
        }
        const bool url = it.key() == "baseUrl" || it.key() == "dictionaryBaseUrl";
        if (it->typeId() != QMetaType::QString || !clean(it->toString())
            || (!url && (!fields.contains(it.key()) || it->toString().isEmpty())))
            return {};
    }

    const auto patch = SettingsPatch::fromForm(values);
    if (!patch.translationId)
        return {};
    const auto *service = catalog.find(View::Translation, *patch.translationId);
    if (!service)
        return {};
    const bool offline = service->capabilities.testFlag(Capability::Offline);
    const auto *dictionary = patch.dictionaryId ? catalog.find(View::Dictionary, *patch.dictionaryId) : nullptr;
    if (patch.dictionaryId && (!dictionary || offline))
        return {};
    if ((patch.sourceLanguage && (offline || languages.supportedId("sources", *patch.sourceLanguage) != *patch.sourceLanguage))
        || (patch.language && (offline || languages.supportedId("targets", *patch.language) != *patch.language))
        || (patch.ocr && languages.supportedId("ocr", *patch.ocr) != *patch.ocr)
        || (patch.uiLanguage && languages.supportedId("ui", *patch.uiLanguage) != *patch.uiLanguage))
        return {};
    const auto usesModel = [](const ApiInfo *info) {
        return info && !info->keyEnv.isEmpty() && info->capabilities.testFlag(Capability::Inference);
    };
    if (patch.model && !usesModel(service) && !usesModel(dictionary))
        return {};
    if (values.contains("chatgptModel") && !service->chatgpt && !(dictionary && dictionary->chatgpt))
        return {};
    if (patch.offlineModel
        && (!offline || !service->offline || !supportsOfflinePair(*service->offline, *patch.offlineModel)))
        return {};
    if (patch.reasoningEffort && (!service->capabilities.testFlag(Capability::ReasoningEffort)
        || (*patch.reasoningEffort != "default" && !Settings::effortLevels.contains(*patch.reasoningEffort))))
        return {};
    if (!service->capabilities.testFlag(Capability::Inference)
        && (patch.sequentialThinking || patch.loopConfirm || patch.glossaryStrategy || patch.sourceTolerance))
        return {};
    if ((patch.glossaryStrategy && !TranslationPolicy::strategies.contains(*patch.glossaryStrategy))
        || (patch.sourceTolerance && !TranslationPolicy::tolerances.contains(*patch.sourceTolerance)))
        return {};

    QVariantMap urls;
    const auto addUrl = [&](const QString &field, const ApiInfo *target) {
        if (!values.contains(field))
            return true;
        const auto url = values.value(field).toString();
        if (offline || !target || target->defaultBaseUrl.isEmpty() || urls.contains(target->id)
            || (!url.isEmpty() && !parseBaseUrl(url).isValid()))
            return false;
        urls.insert(target->id, url);
        return true;
    };
    if (!addUrl("baseUrl", service) || !addUrl("dictionaryBaseUrl", dictionary))
        return {};
    values.remove("baseUrl");
    values.remove("dictionaryBaseUrl");
    if (!urls.isEmpty())
        values.insert("baseUrls", urls);
    return values;
}
}

QVariantList Presets::bundled(const ApiCatalog &catalog, const Languages &languages, const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const auto presets = QJsonDocument::fromJson(file.readAll()).array();
    QVariantList result;
    for (qsizetype i = 0; i < presets.size(); ++i) {
        auto values = presets[i].toObject().toVariantMap();
        const auto name = values.take("name");
        const auto description = values.take("description");
        const auto options = draft(values, catalog, languages);
        if (options.isEmpty() || (name.isValid() && name.typeId() != QMetaType::QString)
            || (description.isValid() && description.typeId() != QMetaType::QString)) {
            Log::write(Log::Warning, "setup.invalid_preset", {{"index", i}});
            continue;
        }
        result.append(QVariantMap{{"name", name.toString()}, {"description", description.toString()}, {"options", options}});
    }
    return result;
}

QVariantMap Presets::fromLink(const QString &link, const ApiCatalog &catalog, const Languages &languages)
{
    if (link.size() > 8192)
        return {};
    const QUrl url(link, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "underlined" || url.authority() != "import"
        || (!url.path().isEmpty() && url.path() != "/") || url.hasFragment())
        return {};

    QVariantMap values;
    const auto items = QUrlQuery(url).queryItems(QUrl::FullyDecoded);
    for (const auto &[key, value] : items) {
        if (values.contains(key) || value.isNull())
            return {};
        if (flags.contains(key)) {
            if (value != "true" && value != "false")
                return {};
            values.insert(key, value == "true");
        } else {
            values.insert(key, value);
        }
    }
    return draft(values, catalog, languages);
}
