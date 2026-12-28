#include "desktop/desktop.h"
#include <QClipboard>
#include <QCursor>
#include <QGuiApplication>
#include <QTimer>

#ifdef UNDERLINED_XCB
#include <xcb/xcb.h>
#endif

#ifdef UNDERLINED_WAYLAND
bool watchWaylandSelection(QObject *parent, QScreen *screen, Desktop::SelectionCallback done);
#endif

namespace {
bool selecting()
{
#if defined(UNDERLINED_XCB) && QT_CONFIG(xcb)
    // Qt's cached mouseButtons() is not updated by a drag inside another app.
    if (auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>()) {
        auto *connection = x11->connection();
        auto *root = xcb_setup_roots_iterator(xcb_get_setup(connection)).data;
        const auto cookie = xcb_query_pointer(connection, root->root);
        auto *reply = xcb_query_pointer_reply(connection, cookie, nullptr);
        const bool down = reply && (reply->mask & XCB_BUTTON_MASK_1);
        free(reply);
        return down;
    }
#endif
    return QGuiApplication::mouseButtons().testFlag(Qt::LeftButton);
}
}

Desktop::SelectionMode Desktop::watchSelection(QObject *context, QScreen *screen, SelectionCallback done)
{
    const auto platform = QGuiApplication::platformName();
#ifdef UNDERLINED_WAYLAND
    if (platform.startsWith("wayland") && watchWaylandSelection(context, screen, done))
        return SelectionMode::NativeWithHint;
#endif
    auto *clipboard = QGuiApplication::clipboard();
    if (platform != "xcb" || !clipboard->supportsSelection())
        return SelectionMode::Range;

    // An X11 selection can change several times during a drag. Read the final
    // value only after release, never the pre-existing selection on activation.
    auto *settled = new QTimer(context);
    settled->setInterval(65);
    QObject::connect(clipboard, &QClipboard::selectionChanged, context, [settled] { settled->start(); });
    QObject::connect(settled, &QTimer::timeout, context, [clipboard, settled, done] {
        if (selecting())
            return;
        settled->stop();
        if (!clipboard->ownsSelection()) {
            const auto text = clipboard->text(QClipboard::Selection);
            if (!text.trimmed().isEmpty())
                done(QCursor::pos(), text);
        }
    });
    return SelectionMode::Native;
}
