#include "importlinks.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileOpenEvent>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QTimer>

bool ImportLinks::eventFilter(QObject *, QEvent *event)
{
    if (event->type() != QEvent::FileOpen)
        return false;
    const auto url = static_cast<QFileOpenEvent *>(event)->url();
    if (url.scheme() != "underlined")
        return false;
    emit received(url.toString(QUrl::FullyEncoded));
    return true;
}

bool ImportLinks::forwardOrListen(const QString &link)
{
#ifdef Q_OS_WIN
    const auto name = qApp->applicationName() + "-import-" + QString::number(qHash(QDir::homePath()));
#else
    const auto name = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/" + qApp->applicationName() + "-import";
#endif
    // Only forward protocol launches. Ordinary starts keep their existing behavior.
    QLocalSocket peer;
    peer.connectToServer(name, QIODevice::WriteOnly);
    if (peer.waitForConnected(500)) {
        if (link.isEmpty())
            return false;
        const auto request = link.size() <= 8192 && !link.contains('\n') ? link.toUtf8() : QByteArray("invalid");
        peer.write(request + '\n');
        return peer.waitForBytesWritten(1000);
    }
#ifndef Q_OS_WIN
    if (peer.error() == QLocalSocket::ConnectionRefusedError)
        QLocalServer::removeServer(name);
#endif
    qApp->installEventFilter(this);
    server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&server, &QLocalServer::newConnection, this, [this] {
        auto *socket = server.nextPendingConnection();
        if (!socket)
            return;
        socket->setReadBufferSize(32769);
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        QTimer::singleShot(2000, socket, &QObject::deleteLater);
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
            if (!socket->canReadLine())
                return;
            const auto line = socket->readLine();
            socket->close();
            emit received(QString::fromUtf8(line.chopped(1)));
        });
    });
    server.listen(name);
    return false;
}
