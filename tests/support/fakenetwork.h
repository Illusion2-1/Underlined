#pragma once

#include <QBuffer>
#include <QNetworkAccessManager>
#include <QNetworkReply>

class FakeReply final : public QNetworkReply
{
public:
    explicit FakeReply(QObject *parent) : QNetworkReply(parent)
    {
        open(ReadOnly | Unbuffered);
    }
    void header(const QByteArray &name, const QByteArray &value) { setRawHeader(name, value); }
    void fail(NetworkError error)
    {
        setError(error, {});
        respond({}, 0);
    }
    void chunk(const QByteArray &bytes)
    {
        data.close();
        data.setData(bytes);
        data.open(ReadOnly);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, 200);
        emit readyRead();
    }
    void respond(QByteArray json, int code = 200)
    {
        data.close();
        data.setData(json);
        data.open(ReadOnly);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, code);
        setFinished(true);
        emit finished();
    }
    void abort() override { aborted = true; }
    bool aborted = false;
protected:
    qint64 readData(char *buffer, qint64 size) override { return data.read(buffer, size); }
private:
    QBuffer data;
};

class FakeNetwork final : public QNetworkAccessManager
{
public:
    FakeReply *reply = nullptr;
    QNetworkRequest request;
    QByteArray body;
    Operation operation = UnknownOperation;
protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &req, QIODevice *outgoing) override
    {
        operation = op;
        request = req;
        body = outgoing ? outgoing->readAll() : QByteArray{};
        reply = new FakeReply(this);
        return reply;
    }
};
