#pragma once

#include "tools.h"
#include "services/network/httprequester.h"
#include <QPointer>

namespace OpenAI {
// The two adapters authenticate independently and share the Responses event protocol.
class Stream : public Requester
{
public:
    ~Stream() override;

protected:
    enum class Route { ApiKey, ChatGpt };
    using Failure = HttpRequester::Failure;
    Stream(QNetworkAccessManager &network, const InferenceInput &input, Route route);
    void post(QNetworkRequest request);
    void fail(Failure error);
    virtual Failure failure(QNetworkReply *reply, const QJsonObject &error);

private:
    void stop();
    void restart();
    void read(bool end);
    bool updatePreview(const QJsonObject &event);
    void failResponse(const QJsonObject &response);
    void complete(const QJsonDocument &response);

    QNetworkAccessManager &network;
    QJsonObject body;
    std::unique_ptr<GlossaryTurn> glossary;
    bool checking = false;
    bool corrected = false;
    const InferenceTask task;
    const Route route;
    QPointer<QNetworkReply> reply;
    QByteArray buffer;
    QByteArray data;
    bool startedEvents = false;
    bool finishedStream = false;

    int translationIndex = -1;
    QString translationId;
    QString arguments;
    QString text;
    QString summary;
    QString lastPreview;
};
}
