#pragma once

#include "terminology.h"
#include <QHash>
#include <QPoint>
#include <QString>
#include <QStringList>
#include <optional>
#include <tl/expected.hpp>

enum class CaptureMode { Text, Ocr };
enum class View { Translation, Dictionary };

struct Settings {
    QString translator;
    QString dictionary;
    QString language = "ZH-HANS";
    QString model = "gpt-4.1-mini";
    QString ocrLanguages = "eng+chi_sim";
    QHash<QString, QString> apiKeys;
    QHash<QString, QString> baseUrls;
    QString offlineModel = "en_zh-Hans";
    bool closeOnClickOutside = false;
    QHash<QString, QString> reasoningEfforts;
    inline static const QStringList effortLevels{"none", "minimal", "low", "medium", "high", "xhigh", "max"};

    bool offline() const { return translator == "bergamot"; }
    bool usesChatGpt() const { return !offline() && (translator == "chatgpt" || dictionary == "chatgpt"); }
};

using TextResult = tl::expected<QString, QString>;

struct Lookup {
    View view;
    QString text;
    Settings settings;
    bool initial = true;
    Terminology glossary;
    std::optional<TermResolutionInput> resolution;

    bool wantsBoth() const
    {
        return !resolution && initial && view == View::Translation && !settings.offline() && !settings.translator.isEmpty()
            && settings.translator == settings.dictionary;
    }
};
