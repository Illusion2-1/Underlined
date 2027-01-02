#pragma once

#include "codec.h"
#include "preview.h"
#include "../stream.h"

namespace OpenAI {
// The two adapters authenticate independently and share the Responses event protocol.
class Stream : public Inference::Stream
{
protected:
    using Route = OpenAI::Route;
    Stream(QNetworkAccessManager &network, const InferenceInput &input, Route route);
    void post(QNetworkRequest request) { send(request, codec.requestBody(mayReplayExamples()), codec.requestsSummary()); }
    virtual Failure failure(QNetworkReply *reply, const QJsonObject &error);

private:
    const Inference::InferencePlan &plan() const override { return codec.plan(); }
    void appendOutput(const QJsonObject &output) override { codec.appendOutput(output); }
    QStringList resetTurn() override;
    bool observeItem(const QJsonValue &item, int index, const char *event);
    bool consume(const QJsonObject &event) override;
    void failResponse(const QJsonObject &response) override;
    void completeJson(const QJsonDocument &response) override;
    void showPreview() override;

    Codec codec;
    Preview draft;
    const Route route;
};
}
