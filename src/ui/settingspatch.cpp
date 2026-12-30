#include "settingspatch.h"
#include "core/ports/offlinemodels.h"
#include <algorithm>

SettingsPatch SettingsPatch::fromForm(const QVariantMap &values)
{
    const auto text = [&](const QString &name) -> std::optional<QString> {
        const auto it = values.constFind(name);
        if (it == values.cend())
            return std::nullopt;
        return it->toString();
    };
    const auto flag = [&](const QString &name) -> std::optional<bool> {
        const auto it = values.constFind(name);
        if (it == values.cend())
            return std::nullopt;
        return it->toBool();
    };

    SettingsPatch patch;
    patch.translationId = text("translationId");
    patch.dictionaryId = text("dictionaryId");
    patch.offlineModel = text("offlineModel");
    patch.model = text("model");
    patch.vectorBaseUrl = text("vectorBaseUrl");
    patch.embeddingModel = text("embeddingModel");
    patch.rerankModel = text("rerankModel");
    patch.reasoningEffort = text("reasoningEffort");
    patch.sourceLanguage = text("sourceLanguage");
    patch.language = text("language");
    patch.ocr = text("ocr");
    patch.uiLanguage = text("uiLanguage");
    patch.glossaryStrategy = text("glossaryStrategy");
    patch.sourceTolerance = text("sourceTolerance");
    patch.sequentialThinking = flag("sequentialThinking");
    patch.loopConfirm = flag("loopConfirm");
    patch.closeOnClickOutside = flag("closeOnClickOutside");
    const auto urls = values.value("baseUrls").toMap();
    for (auto it = urls.cbegin(); it != urls.cend(); ++it)
        patch.baseUrls.insert(it.key(), it->toString().trimmed());
    const auto models = values.value("models").toMap();
    for (auto it = models.cbegin(); it != models.cend(); ++it)
        patch.models.insert(it.key(), it->toString().trimmed());
    return patch;
}

bool supportsOfflinePair(const OfflineModels &models, const QString &id)
{
    const auto pairs = models.pairs();
    return std::any_of(pairs.cbegin(), pairs.cend(), [&](const auto &pair) { return pair.id() == id; });
}
