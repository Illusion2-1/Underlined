#include "desktop/desktop.h"
#include <QAbstractNativeEventFilter>
#include <QCursor>
#include <QGuiApplication>
#include <QPixmap>
#include <windows.h>

namespace {
class WinShortcuts final : public Shortcuts, public QAbstractNativeEventFilter
{
public:
    explicit WinShortcuts(QObject *parent) : Shortcuts(parent) {}
    ~WinShortcuts() override
    {
        if (textBound)
            UnregisterHotKey(nullptr, 1);
        if (ocrBound)
            UnregisterHotKey(nullptr, 2);
    }
    void bind() override
    {
        QCoreApplication::instance()->installNativeEventFilter(this);
        constexpr UINT modifiers = MOD_CONTROL | MOD_ALT | MOD_NOREPEAT;
        textBound = RegisterHotKey(nullptr, 1, modifiers, 'Z');
        ocrBound = RegisterHotKey(nullptr, 2, modifiers, 'X');
        emit bindings(textBound ? "Ctrl + Alt + Z" : "", ocrBound ? "Ctrl + Alt + X" : "",
                      textBound && ocrBound ? "shortcuts.enabled" : "shortcuts.conflict");
    }
    bool nativeEventFilter(const QByteArray &, void *message, qintptr *) override
    {
        const auto *msg = static_cast<MSG *>(message);
        if (msg->message != WM_HOTKEY || (msg->wParam != 1 && msg->wParam != 2))
            return false;
        emit activated(msg->wParam == 1 ? CaptureMode::Text : CaptureMode::Ocr);
        return true;
    }
private:
    bool textBound = false, ocrBound = false;
};
}

Shortcuts *Shortcuts::create(QObject *parent) { return new WinShortcuts(parent); }

void Desktop::detachPrivateConsole()
{
    // Older Windows versions ignore consoleAllocationPolicy and create a
    // console on double-click. Keep shared terminals and redirected stdout.
    DWORD mode, pid;
    if (GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) &&
        GetConsoleProcessList(&pid, 1) == 1 && pid == GetCurrentProcessId())
        FreeConsole();
}

Qt::MouseButtons Desktop::pointerButtons()
{
    if (GetAsyncKeyState(VK_RBUTTON) & 0x8000)
        return Qt::RightButton;
    return (GetAsyncKeyState(VK_LBUTTON) & 0x8000) ? Qt::LeftButton : Qt::NoButton;
}

QScreen *Desktop::activeScreen()
{
    auto *screen = QGuiApplication::screenAt(QCursor::pos());
    return screen ? screen : QGuiApplication::primaryScreen();
}

void Desktop::screenshot(QObject *, QScreen *screen, QRect rect, ImageCallback done)
{
    done(screen->grabWindow(0, rect.x(), rect.y(), rect.width(), rect.height()).toImage());
}
