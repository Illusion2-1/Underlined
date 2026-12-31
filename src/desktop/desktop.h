#pragma once

#include "core/domain/types.h"
#include <QImage>
#include <QScreen>
#include <functional>

class Shortcuts : public QObject
{
    Q_OBJECT
public:
    static Shortcuts *create(QObject *parent);
    virtual void bind() = 0;
    virtual QString editor() const { return {}; }
    virtual bool configure() { return false; }
signals:
    void configurationFailed();
    void activated(CaptureMode mode);
    void bindings(QString text, QString ocr, QString statusId);
protected:
    using QObject::QObject;
};

namespace Desktop {
QScreen *activeScreen();
#ifdef Q_OS_WIN
void detachPrivateConsole();
#endif
#ifdef Q_OS_LINUX
// Only observe a new PRIMARY selection while explicitly armed. Never read CLIPBOARD.
using SelectionCallback = std::function<void(QPoint, TextResult)>;
enum class SelectionMode { Range, Native, NativeWithHint };
SelectionMode watchSelection(QObject *context, QScreen *screen, SelectionCallback done);
#else
Qt::MouseButtons pointerButtons();
#endif
// Executed in a disposable child process so a hung accessibility client can be cancelled.
QString textBetween(QPoint start, QPoint end);
using ImageCallback = std::function<void(QImage)>;
void screenshot(QObject *context, QScreen *screen, QRect localRect, ImageCallback done);
QRect scaleCrop(QRect selection, QSize logicalSize, QSize imageSize);
}
