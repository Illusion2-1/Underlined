#pragma once

#include <QHash>
#include <QVariant>
#include <optional>

// Missing fields keep their current value. A present empty string can clear
// an override. Credentials never enter this patch.
struct SettingsPatch {
    std::optional<QString> translationId;
    std::optional<QString> dictionaryId;
    std::optional<QString> offlineModel;
    std::optional<QString> model;
    std::optional<QString> vectorBaseUrl;
    std::optional<QString> embeddingModel;
    std::optional<QString> rerankModel;
    std::optional<QString> reasoningEffort;
    std::optional<QString> sourceLanguage;
    std::optional<QString> language;
    std::optional<QString> ocr;
    std::optional<QString> uiLanguage;
    std::optional<QString> glossaryStrategy;
    std::optional<QString> sourceTolerance;
    std::optional<bool> sequentialThinking;
    std::optional<bool> loopConfirm;
    std::optional<bool> closeOnClickOutside;
    QHash<QString, QString> baseUrls;
    QHash<QString, QString> models;

    static SettingsPatch fromForm(const QVariantMap &values);
};

class OfflineModels;
bool supportsOfflinePair(const OfflineModels &models, const QString &id);
