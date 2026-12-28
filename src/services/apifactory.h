#pragma once

#include "core/requestfactory.h"
#include "core/apicatalog.h"
#include <functional>

struct TranslationInput {
    QString text;
    QString language;
    QString apiKey;
    QUrl baseUrl;
    QString offlineModel;
    QList<TermMatch> matches;
};

enum class InferenceTask { Translation, Dictionary, Both, Glossary };

struct InferenceInput {
    QString input;
    QString language;
    QString model;
    QString apiKey;
    InferenceTask task;
    QUrl baseUrl;
    QString reasoningEffort;
    Terminology glossary;
};

struct DictionaryInput {
    QString term;
    QString apiKey;
};

// Registration is done at startup. Only the selected credential goes to the adapter.
class ApiFactory final : public RequestFactory
{
public:
    using TranslationAdapter = std::function<CreatedRequest(const TranslationInput &)>;
    using InferenceAdapter = std::function<CreatedRequest(const InferenceInput &)>;
    using DictionaryAdapter = std::function<CreatedRequest(const DictionaryInput &)>;

    bool addTranslation(ApiInfo info, TranslationAdapter adapter);
    bool addInference(ApiInfo info, InferenceAdapter adapter);
    bool addDictionary(ApiInfo info, DictionaryAdapter adapter);
    const ApiCatalog &catalog() const { return available; }
    CreatedRequest create(const Lookup &query) const override;

private:
    using Builder = std::function<CreatedRequest(const Lookup &, const QString &, const QUrl &)>;
    struct Entry {
        QString keyEnv;
        QString defaultBaseUrl;
        Builder build;
    };
    QHash<QString, Entry> translations;
    QHash<QString, Entry> dictionaries;
    ApiCatalog available;
};
