#pragma once

#include <QJsonDocument>
#include <QJsonObject>
#include <optional>

namespace Inference {
// One HTTP response. Pull events one at a time: consuming one may end the turn.
class StreamBody
{
public:
    void append(const QByteArray &bytes) { buffer += bytes; }
    bool looksLikeJson() const;
    QJsonDocument json() const { return QJsonDocument::fromJson(buffer); }
    std::optional<QJsonObject> nextEvent();

private:
    QByteArray buffer;
    QByteArray data;
    qsizetype offset = 0;
    bool startedEvents = false;
};
}
