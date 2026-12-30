#pragma once

#include "../inferencerun.h"
#include <QJsonArray>

namespace Gemini {
class Codec
{
public:
    explicit Codec(const InferenceInput &input);
    const Inference::InferencePlan &plan() const { return run.plan(); }
    QJsonObject requestBody() const;
    Inference::Outcome complete(const QJsonArray &parts);
    void appendOutput(const QJsonObject &output);
    bool requestsSummary() const { return thinking.contains("includeThoughts"); }
    bool requestsEffort() const { return thinking.contains("thinkingLevel") || thinking.contains("thinkingBudget"); }
    void disableSummary() { thinking.remove("includeThoughts"); }
    bool streamsTranslation() const;
    void disableArgumentStreaming() { streamArguments = false; }

private:
    Inference::InferenceRun run;
    QJsonObject thinking;
    bool streamArguments;
    QJsonArray contents;
    QJsonArray pending;
};
}
