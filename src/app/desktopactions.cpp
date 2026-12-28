#include "desktopactions.h"
#include "ui/controller.h"
#include "core/log.h"
#include <QGuiApplication>
#include <QStandardPaths>

DesktopActions::DesktopActions(Controller &controller, ScreenCapture &capture, Shortcuts &keys)
    : controller(controller), capture(capture), hotkeys(keys)
{
    connect(&controller.settings(), &UserSettings::changed, this, &DesktopActions::shortcutsChanged);
    connect(&keys, &Shortcuts::activated, this, [this](CaptureMode mode) {
        Log::write(Log::Debug, "shortcuts.activated", {{"mode", mode == CaptureMode::Ocr ? "ocr" : "text"}});
        begin(mode == CaptureMode::Ocr);
    });
    connect(&keys, &Shortcuts::bindings, this, [this](QString text, QString ocr, QString state) {
        Log::write(state == "shortcuts.enabled" ? Log::Info : Log::Warning, "shortcuts.bindings",
                   {{"status", state}, {"text", !text.isEmpty()}, {"ocr", !ocr.isEmpty()}});
        labels = {text, ocr, state};
        emit shortcutsChanged();
    });
    connect(&keys, &Shortcuts::configurationFailed, this, &DesktopActions::shortcutConfigurationFailed);
    connect(this, &DesktopActions::shortcutConfigurationFailed, this, [] {
        Log::write(Log::Warning, "shortcuts.configuration_failed");
    });
    connect(&capture, &ScreenCapture::nativeHint, this, &DesktopActions::nativeHint);
    connect(&capture, &ScreenCapture::selectionEnded, this, &DesktopActions::selectionEnded);
    connect(&capture, &ScreenCapture::selecting, this, &DesktopActions::selecting);
}

QStringList DesktopActions::shortcuts() const
{
    const auto unbound = qtTrId("shortcuts.unbound");
    return {labels[0].isEmpty() ? unbound : labels[0], labels[1].isEmpty() ? unbound : labels[1],
            qtTrId(qPrintable(labels[2]))};
}

bool DesktopActions::hasOcr() const
{
    return !QStandardPaths::findExecutable("tesseract").isEmpty();
}

void DesktopActions::begin(bool ocr)
{
    if (controller.keyringBusy()) {
        Log::write(Log::Debug, "capture.keyring_busy");
        return;
    }
    if (!ocr && capture.awaitingSelection()) {
        Log::write(Log::Debug, "capture.cancel_requested", {{"reason", "repeated_activation"}});
        return controller.dismiss();
    }
    controller.begin(ocr ? CaptureMode::Ocr : CaptureMode::Text);
}

void DesktopActions::configureShortcuts()
{
    if (!hotkeys.configure())
        emit shortcutConfigurationFailed();
}

void DesktopActions::showHint(QWindow *window)
{
    const auto area = capture.screen()->availableGeometry();
    window->setScreen(capture.screen());
    window->setPosition(area.center().x() - window->width() / 2, area.top() + 36);
    window->show();
}

void DesktopActions::showOverlay(QWindow *window)
{
    window->setScreen(capture.screen());
    window->setGeometry(capture.screen()->geometry());
    window->showFullScreen();
    window->requestActivate();
}

QPoint DesktopActions::place(QWindow *window, QSize size, bool moved, QPoint delta)
{
    const auto anchor = controller.result().anchor();
    const bool wayland = QGuiApplication::platformName().startsWith("wayland");
    const bool opening = !window->isVisible();
    auto *screen = moved ? window->screen() : QGuiApplication::screenAt(anchor);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const auto area = screen->availableGeometry();
    QPoint pos;
    if (moved) {
        pos = wayland ? screen->geometry().topLeft() + window->mask().boundingRect().topLeft()
                      : window->position();
        pos += delta;
    } else {
        const auto offset = [](int x, int end, int extent) {
            return x + 14 + extent <= end ? x + 14 : x - extent - 14;
        };
        pos = {offset(anchor.x(), area.right() + 1, size.width()),
               offset(anchor.y(), area.bottom() + 1, size.height())};
    }
    pos.setX(qMax(area.left(), qMin(pos.x(), area.right() + 1 - size.width())));
    pos.setY(qMax(area.top(), qMin(pos.y(), area.bottom() + 1 - size.height())));

    if (opening)
        window->setScreen(screen);
    // Wayland does not allow absolute positioning of top-level windows.
    if (wayland) {
        pos -= screen->geometry().topLeft();
        window->setMask(QRegion(QRect(pos, size)));
        if (opening)
            window->showFullScreen();
    } else {
        window->setGeometry(QRect(pos, size));
        if (opening) {
            window->show();
            if (QGuiApplication::platformName() != "offscreen")
                window->raise();
        }
    }
    if (opening && controller.settings().current().closeOnClickOutside)
        window->requestActivate();
    return wayland ? pos : QPoint{};
}
