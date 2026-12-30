#pragma once

#include "historylookup.h"
#include "inferencerun.h"
#include "services/network/httprequester.h"

namespace Inference {
// Transport and multi-turn lifecycle shared by the streaming inference protocols.
class Stream : public Requester
{
public:
    ~Stream() override;

protected:
    using Failure = HttpRequester::Failure;
    Stream(QNetworkAccessManager &network, const InferenceInput &input, const QString &service, bool apiKey);
    void send(QNetworkRequest request, const QJsonObject &body, bool summary);
    void fail(Failure error);
    void restart(const char *outcome, const char *reason = nullptr);
    void advance(Outcome outcome);
    void measureTokens(qint64 count);
    void publish(const QString &text, const QStringList &lines, bool summary);

    const bool translating;
    NetworkTrace trace;
    QPointer<QNetworkReply> reply;

private:
    virtual const InferencePlan &plan() const = 0;
    virtual void appendOutput(const QJsonObject &output) = 0;
    virtual QStringList resetTurn() = 0;
    virtual void failResponse(const QJsonObject &response) = 0;
    virtual void completeJson(const QJsonDocument &response) = 0;
    virtual bool consume(const QJsonObject &event) = 0;
    virtual void showPreview() = 0;
    void stop(const char *outcome, const char *reason = nullptr);
    void read(bool end);

    QNetworkAccessManager &network;
    const QString service;
    const bool apiKey;
    std::unique_ptr<HistoryLookup> history;
    QString previousDraft;
    qint64 received = 0;
    qint64 tokens = -1;
    int events = 0;
    bool previewStarted = false;
    bool summaryStarted = false;
    QByteArray buffer;
    QByteArray data;
    bool startedEvents = false;
    bool finishedStream = false;
};
}
