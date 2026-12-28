#include "desktop.h"
#include <QGuiApplication>
#include <QCursor>
#include <QPixmap>

QRect Desktop::scaleCrop(QRect selection, QSize logicalSize, QSize imageSize)
{
    if (logicalSize.isEmpty() || imageSize.isEmpty())
        return {};
    const auto transform = QTransform::fromScale(qreal(imageSize.width()) / logicalSize.width(),
                                                 qreal(imageSize.height()) / logicalSize.height());
    return transform.mapRect(selection).intersected(QRect(QPoint(), imageSize));
}

#ifndef Q_OS_LINUX
QScreen *Desktop::activeScreen()
{
    auto *screen = QGuiApplication::screenAt(QCursor::pos());
    return screen ? screen : QGuiApplication::primaryScreen();
}

void Desktop::screenshot(QObject *, QScreen *screen, QRect rect, ImageCallback done)
{
    done(screen->grabWindow(0, rect.x(), rect.y(), rect.width(), rect.height()).toImage());
}
#endif
