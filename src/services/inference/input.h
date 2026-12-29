#pragma once

#include "core/domain/terminology.h"
#include "core/domain/translationpolicy.h"
#include "core/ports/history.h"
#include <QUrl>
#include <memory>

enum class InferenceTask { Translation, Dictionary, Both, Glossary };

struct InferenceInput {
    QString input;
    QString language;
    QString model;
    QString apiKey;
    InferenceTask task = InferenceTask::Translation;
    QUrl baseUrl;
    QString reasoningEffort;
    Terminology glossary;
    TermResolutionInput resolution;
    QByteArray jpeg;
    TranslationPolicy policy;
    QString sourceLanguage = "AUTO";
    std::shared_ptr<HistoryReader> history;
    QString embeddingModel;
    QString rerankModel;

    bool canSearchRemote() const
    {
        return history && baseUrl.isValid() && !apiKey.trimmed().isEmpty()
            && !embeddingModel.trimmed().isEmpty() && !rerankModel.trimmed().isEmpty();
    }
};
