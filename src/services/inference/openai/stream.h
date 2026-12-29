#pragma once

#include "codec.h"
#include "preview.h"
#include "../historylookup.h"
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
    void stop(const char *outcome, const char *reason = nullptr);
    void restart(const char *outcome, const char *reason = nullptr);
    bool observeItem(const QJsonValue &item, int index, const char *event);
    void read(bool end);
    void failResponse(const QJsonObject &response);
    void complete(const QJsonDocument &response);

    QNetworkAccessManager &network;
    Codec codec;
    std::unique_ptr<Inference::HistoryLookup> history;
    Preview draft;
    const Route route;
    const bool translating;
    NetworkTrace trace;
    qint64 received = 0;
    qint64 tokens = -1;
    int events = 0;
    bool previewStarted = false;
    bool summaryStarted = false;
    QPointer<QNetworkReply> reply;
    QByteArray buffer;
    QByteArray data;
    bool startedEvents = false;
    bool finishedStream = false;
};
}
