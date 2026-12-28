#pragma once

#include "services/apifactory.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

namespace OpenAI {
QJsonObject requestBody(const InferenceInput &input);
LookupResult readToolCalls(const QJsonDocument &response, InferenceTask task);

class GlossaryTurn
{
public:
    explicit GlossaryTurn(const InferenceInput &input);
    QJsonObject discovery(const QJsonObject &body) const;
    bool apply(const QJsonDocument &response, QJsonObject &body);
    bool accepts(const QString &translation) const;
    QList<TermObservation> observations;

private:
    QString unmatched;
    QString payload;
    QMap<QString, QString> terms;
};
}
