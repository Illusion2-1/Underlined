#pragma once

#include "history.h"
#include "translationpolicy.h"
#include <QFlags>
#include <QHash>
#include <QPoint>
#include <QString>
#include <QStringList>
#include <tl/expected.hpp>

enum class CaptureMode { Text, Ocr, Image };
enum class View { Translation, Dictionary };

enum class Capability {
    Translation = 1 << 0,
    Dictionary = 1 << 1,
    Inference = 1 << 2,
    CombinedLookup = 1 << 3,
    GlossaryDiscovery = 1 << 4,
    GlossaryResolution = 1 << 5,
    ReasoningEffort = 1 << 6,
    Streaming = 1 << 7,
    Offline = 1 << 8,
    ImageInput = 1 << 9,
};
Q_DECLARE_FLAGS(Capabilities, Capability)
Q_DECLARE_OPERATORS_FOR_FLAGS(Capabilities)

struct VectorConfig {
    inline static const QString keyEnv = "UNDERLINED_VECTOR_API_KEY";
    QString baseUrl;
    QString embeddingModel;
    QString rerankModel;
};

struct Settings {
    QString translator;
    QString dictionary;
    QString sourceLanguage = "AUTO";
    QString language = "ZH-HANS";
    QString model; // Optional single-model override for callers without per-service settings.
    QHash<QString, QString> models;
    QString modelFor(const QString &id, const QString &fallback = {}) const
    {
        return models.value(id, model.isNull() ? fallback : model);
    }
    QString ocrLanguages = "eng+chi_sim";
    QHash<QString, QString> apiKeys;
    QHash<QString, QString> baseUrls;
    QString offlineModel = "en_zh-Hans";
    bool closeOnClickOutside = false;
    QHash<QString, QString> reasoningEfforts;
    TranslationPolicy translationPolicy;
    HistoryPolicy history;
    VectorConfig vector;
    QString preprocessingScript;
    inline static const QStringList effortLevels{"none", "minimal", "low", "medium", "high", "xhigh", "max"};
};

using TextResult = tl::expected<QString, QString>;
