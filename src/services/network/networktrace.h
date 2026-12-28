#pragma once

#include <QElapsedTimer>
#include <QJsonObject>

class QNetworkReply;

// Per HTTP exchange, separate from cumulative lookup usage.
class NetworkTrace
{
public:
    void start(qint64 trace, int turn, const char *method, qint64 sent, QJsonObject details = {});
    void firstByte();
    void finish(const QNetworkReply &reply, qint64 received, const char *outcome,
                const char *reason = nullptr, QJsonObject details = {}) const;
    QJsonObject context(QJsonObject details = {}) const;

private:
    QElapsedTimer timer;
    QJsonObject fields;
    qint64 firstByteMs = -1;
};
