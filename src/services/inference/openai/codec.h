#pragma once

#include "../inferencerun.h"
#include <QJsonArray>
#include <QJsonDocument>

namespace OpenAI {
enum class Route { ApiKey, ChatGpt };
bool validNamespace(Route route, const QJsonValue &item);

// Keep Responses-specific history out of the provider-independent run.
class Codec
{
public:
    Codec(const InferenceInput &input, Route route);
    QJsonObject requestBody() const;
    Inference::Outcome complete(const QJsonDocument &response);
    Inference::PreviewMode previewMode() const { return run.plan().preview; }

private:
    Inference::InferenceRun run;
    Route route;
    QString model;
    QString effort;
    QJsonArray history;
    QJsonObject userMessage() const;
};
}
