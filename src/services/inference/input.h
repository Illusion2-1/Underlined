#pragma once

#include "core/domain/terminology.h"
#include <QUrl>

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
};
