#pragma once

#include "core/domain/types.h"
#include <QObject>

class Capture : public QObject
{
    Q_OBJECT
public:
    virtual void start(quint64 id, CaptureMode mode, const QString &languages) = 0;
    virtual void cancel() = 0;
signals:
    void reading(quint64 id, QPoint anchor);
    void finished(quint64 id, TextResult result);
    void imageReady(quint64 id, QByteArray jpeg);
    void cancelled(quint64 id);
};
