#include "inputmapper.h"
#include "core/ports/requestfactory.h"

namespace Inference {
InferenceInput InputMapper::map(const Lookup &query, const QString &key, const QUrl &baseUrl) const
{
    const auto &settings = query.settings;
    InferenceInput input{query.text, settings.language, settings.modelFor(service, defaultModel), key};
    input.baseUrl = baseUrl;
    const bool supportsEffort = features.testFlag(Capability::ReasoningEffort);
    if (query.resolution) {
        input.task = InferenceTask::Glossary;
        auto &term = input.resolution;
        term = *query.resolution;
        if (!term.model.isEmpty())
            input.model = term.model;
        if (!supportsEffort || !Settings::effortLevels.contains(term.reasoningEffort))
            term.reasoningEffort.clear();
        input.reasoningEffort = term.reasoningEffort;
        return input;
    }

    input.sourceLanguage = settings.sourceLanguage;
    if (query.view == View::Dictionary) {
        input.task = InferenceTask::Dictionary;
        return input;
    }

    input.task = query.wantsBoth(features) ? InferenceTask::Both : InferenceTask::Translation;
    input.jpeg = query.jpeg;
    input.policy = settings.translationPolicy;
    if (supportsEffort)
        input.reasoningEffort = settings.reasoningEfforts.value(service);
    if (features.testFlag(Capability::GlossaryDiscovery))
        input.glossary = query.glossary;
    if (query.history && settings.history.permitsSearch() && query.jpeg.isEmpty()) {
        input.history = query.history;
        input.vectorApi = VectorApi::fromSettings(settings);
    }
    return input;
}
}
