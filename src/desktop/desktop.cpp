#include "desktop.h"
#include <QTransform>

QRect Desktop::scaleCrop(QRect selection, QSize logicalSize, QSize imageSize)
{
    if (logicalSize.isEmpty() || imageSize.isEmpty())
        return {};
    const auto transform = QTransform::fromScale(qreal(imageSize.width()) / logicalSize.width(),
                                                 qreal(imageSize.height()) / logicalSize.height());
    return transform.mapRect(selection).intersected(QRect(QPoint(), imageSize));
}
