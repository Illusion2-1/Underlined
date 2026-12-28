#pragma once

#include "../inferencerun.h"

namespace OpenAI {
// One Responses turn. Tool names have already passed the plan and namespace checks.
class Preview
{
public:
    bool item(const QJsonValue &item, int index, const Inference::ToolSpec *tool, Inference::PreviewMode mode);
    bool update(const QJsonObject &event, Inference::PreviewMode mode);
    QString translation() const;
    QStringList progress(int turn) const;
    bool hasSummary() const { return !heading.isEmpty(); }

private:
    bool summary(const QString &id, int index, int part, const QString &fragment, bool append);
    int translationIndex = -1;
    QString translationId;
    QString arguments;
    QString text;
    QStringList tools;
    bool thinking = false;
    QString reasoningId;
    int reasoningIndex = -1;
    int summaryIndex = -1;
    QString heading;
    bool headingComplete = false;
};
}
