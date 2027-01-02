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
    QJsonObject requestBody(bool includeExamples = true) const;
    bool shortenTurn() { return run.shortenTurn(); }
    Inference::Outcome complete(const QJsonDocument &response);
    void appendOutput(const QJsonObject &output);
    const Inference::InferencePlan &plan() const { return run.plan(); }
    bool requestsSummary() const { return summary; }
    bool requestsEffort() const { return !effort.isEmpty(); }
    void disableSummary() { summary = false; }

private:
    Inference::InferenceRun run;
    qsizetype segmentStart = -1;
    qsizetype examplesIndex = -1;
    Route route;
    QString model;
    QString effort;
    bool summary;
    QJsonArray history;
    QStringList pendingCalls;
    QJsonObject userMessage() const;
};
}
