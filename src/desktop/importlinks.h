#pragma once

#include <QLocalServer>

// Forward command-line import links to an existing instance for this user.
class ImportLinks final : public QObject
{
    Q_OBJECT
public:
    bool forwardOrListen(const QString &link);

signals:
    void received(QString link);

private:
    QLocalServer server;
};
