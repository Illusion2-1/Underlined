#pragma once

#include "codec.h"

namespace OpenAI {
class Preview
{
public:
    bool update(const QJsonObject &event, Route route, Inference::PreviewMode mode);
    QString takeChangedText();
    bool hasText() const { return !lastPreview.isEmpty(); }

private:
    int translationIndex = -1;
    QString translationId;
    QString arguments;
    QString text;
    QString summary;
    QString lastPreview;
};
}
