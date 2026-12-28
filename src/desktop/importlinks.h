#pragma once

#include <QLocalServer>

// Desktop URL handlers either start a process with a URL or deliver a FileOpen event.
class ImportLinks final : public QObject
{
    Q_OBJECT
public:
    bool forwardOrListen(const QString &link);

signals:
    void received(QString link);

private:
    bool eventFilter(QObject *watched, QEvent *event) override;
    QLocalServer server;
};
