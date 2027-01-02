#pragma once

#include "core/domain/terminology.h"
#include "core/domain/modelinfo.h"
#include "core/domain/translationpolicy.h"
#include "core/ports/history.h"
#include "services/vectorapi.h"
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
    VectorApi vectorApi;
    ModelInfo limits;

    bool translates() const { return task == InferenceTask::Translation || task == InferenceTask::Both; }
    bool wantsSummary() const { return translates() && reasoningEffort != "none"; }
    bool canSearchHistory() const { return translates() && history && jpeg.isEmpty(); }
};
