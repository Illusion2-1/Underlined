#pragma once

#include "preview.h"
#include "services/network/httprequester.h"
#include <QPointer>

namespace OpenAI {
// The two adapters authenticate independently and share the Responses event protocol.
class Stream : public Requester
{
public:
    ~Stream() override;

protected:
    using Route = OpenAI::Route;
    using Failure = HttpRequester::Failure;
    Stream(QNetworkAccessManager &network, const InferenceInput &input, Route route);
    void post(QNetworkRequest request);
    void fail(Failure error);
    virtual Failure failure(QNetworkReply *reply, const QJsonObject &error);

private:
    void stop();
    void restart();
    void read(bool end);
    void failResponse(const QJsonObject &response);
    void complete(const QJsonDocument &response);

    QNetworkAccessManager &network;
    Codec codec;
    Preview draft;
    const Route route;
    QPointer<QNetworkReply> reply;
    QByteArray buffer;
    QByteArray data;
    bool startedEvents = false;
    bool finishedStream = false;
};
}
