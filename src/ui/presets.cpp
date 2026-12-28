#include "presets.h"
#include "languages.h"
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
    const auto *service = catalog.find(View::Translation, values.value("translationId").toString());
    if (!service)
        return {};
    const bool offline = service->capabilities.testFlag(Capability::Offline);
    const bool inference = service->capabilities.testFlag(Capability::Inference);
    const auto *dictionary = catalog.find(View::Dictionary, values.value("dictionaryId").toString());
    const auto usesModel = [](const ApiInfo *info) {
        return info && !info->keyEnv.isEmpty() && info->capabilities.testFlag(Capability::Inference);
    };

    QVariantMap urls;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        const auto &key = it.key();
        const auto &value = it.value();
        if (flags.contains(key)) {
            if (value.typeId() != QMetaType::Bool || (key != "closeOnClickOutside" && !inference))
                return {};
            continue;
        }
        if (value.typeId() != QMetaType::QString)
            return {};
        const auto text = value.toString();
        if (!clean(text))
            return {};
        if (key == "baseUrl" || key == "dictionaryBaseUrl") {
            const auto *target = key == "baseUrl" ? service : dictionary;
            if (offline || !target || target->defaultBaseUrl.isEmpty() || urls.contains(target->id)
                || (!text.isEmpty() && !parseBaseUrl(text).isValid()))
                return {};
            urls.insert(target->id, text);
        } else if (text.isEmpty()) {
            return {};
        } else if (key == "translationId") {
            continue;
        } else if (key == "dictionaryId") {
            if (!dictionary || offline)
                return {};
        } else if (key == "language" || key == "ocr" || key == "uiLanguage") {
            const auto group = key == "language" ? "targets" : key == "ocr" ? "ocr" : "ui";
            if ((offline && key == "language") || languages.supportedId(group, text) != text)
                return {};
        } else if (key == "model") {
            if (!usesModel(service) && !usesModel(dictionary))
                return {};
        } else if (key == "chatgptModel") {
            if (!service->chatgpt && !(dictionary && dictionary->chatgpt))
                return {};
        } else if (key == "offlineModel") {
            if (!offline || !service->offline)
                return {};
            const auto pairs = service->offline->pairs();
            if (std::none_of(pairs.cbegin(), pairs.cend(), [&](const auto &pair) { return pair.id() == text; }))
                return {};
        } else if (key == "reasoningEffort") {
            if (!service->capabilities.testFlag(Capability::ReasoningEffort)
                || (text != "default" && !Settings::effortLevels.contains(text)))
                return {};
        } else if (key == "glossaryStrategy") {
            if (!inference || !TranslationPolicy::strategies.contains(text))
                return {};
        } else if (key == "sourceTolerance") {
            if (!inference || !TranslationPolicy::tolerances.contains(text))
                return {};
        } else {
            return {};
        }
    }
    values.remove("baseUrl");
    values.remove("dictionaryBaseUrl");
    if (!urls.isEmpty())
        values.insert("baseUrls", urls);
    return values;
}
}

QVariantList Presets::bundled(const ApiCatalog &catalog, const Languages &languages)
{
    QFile file(":/presets.json");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const auto presets = QJsonDocument::fromJson(file.readAll()).array();
    QVariantList result;
    for (qsizetype i = 0; i < presets.size(); ++i) {
        auto values = presets[i].toObject().toVariantMap();
        const auto name = values.take("name").toString();
        const auto description = values.take("description").toString();
        const auto options = draft(values, catalog, languages);
        if (options.isEmpty()) {
            Log::write(Log::Warning, "setup.invalid_preset", {{"index", i}});
            continue;
        }
        result.append(QVariantMap{{"name", name}, {"description", description}, {"options", options}});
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
