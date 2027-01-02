#pragma once

#include "core/domain/types.h"
#include <QImage>
#include <QScreen>
#include <functional>
#ifdef Q_OS_WIN
#include "windows/selection.h"
#endif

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
using ImageCallback = std::function<void(QImage)>;
void screenshot(QObject *context, QScreen *screen, QRect localRect, ImageCallback done);
QRect scaleCrop(QRect selection, QSize logicalSize, QSize imageSize);

// Run textBetween in a child process so a hung accessibility client can be cancelled.
#ifdef Q_OS_WIN
QString textBetween(QPoint start, QPoint end, WindowsSelection::Failure &failure);
void detachPrivateConsole();
Qt::MouseButtons pointerButtons();
#elif defined(Q_OS_LINUX)
QString textBetween(QPoint start, QPoint end);
// Only observe a new PRIMARY selection while explicitly armed. Never read CLIPBOARD.
using SelectionCallback = std::function<void(QPoint, TextResult)>;
enum class SelectionMode { Range, Native, NativeWithHint };
SelectionMode watchSelection(QObject *context, QScreen *screen, SelectionCallback done);
#endif
}
