#pragma once

#include <QStringList>

// Shared by the foreground LLM translation services, independent of a glossary book.
struct TranslationPolicy {
    QString strategy = "translator";
    QString sourceTolerance = "names";
    bool sequentialThinking = false;
    bool loopConfirm = false;
    inline static const QStringList strategies{"reader", "translator", "innovator"};
    inline static const QStringList tolerances{"strict", "names", "unchecked"};
};
