#include "desktop/desktop.h"
#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <windows.h>
#include <wrl/client.h>
#include <initguid.h>
#include <uiautomation.h>

namespace {
using Microsoft::WRL::ComPtr;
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

QString readRange(POINT start)
{
    ComPtr<IUIAutomation> automation;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IUIAutomation, reinterpret_cast<void **>(automation.GetAddressOf()))))
        return {};
    ComPtr<IUIAutomationElement> element;
    ComPtr<IUIAutomationTreeWalker> tree;
    if (FAILED(automation->ElementFromPoint(start, &element)) ||
        FAILED(automation->get_ControlViewWalker(&tree)))
        return {};

    ComPtr<IUIAutomationTextPattern> pattern;
    for (int depth = 0; element && depth < 12; ++depth) {
        BOOL password = FALSE;
        if (FAILED(element->get_CurrentIsPassword(&password)) || password)
            return {};
        if (SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_IUIAutomationTextPattern,
                      reinterpret_cast<void **>(pattern.GetAddressOf()))) && pattern)
            break;
        ComPtr<IUIAutomationElement> parent;
        if (FAILED(tree->GetParentElement(element.Get(), &parent)))
            return {};
        element = std::move(parent);
    }
    ComPtr<IUIAutomationTextRangeArray> selection;
    ComPtr<IUIAutomationTextRange> range;
    int count = 0;
    if (!pattern || FAILED(pattern->GetSelection(&selection)) || !selection ||
        FAILED(selection->get_Length(&count)) || count != 1 ||
        FAILED(selection->GetElement(0, &range)) || !range)
        return {};
    BSTR text = nullptr;
    if (FAILED(range->GetText(8001, &text)) || !text)
        return {};
    auto value = QString::fromWCharArray(text, SysStringLen(text));
    SysFreeString(text);
    return value;
}
}

Shortcuts *Shortcuts::create(QObject *parent) { return new WinShortcuts(parent); }

Qt::MouseButtons Desktop::pointerButtons()
{
    if (GetAsyncKeyState(VK_RBUTTON) & 0x8000)
        return Qt::RightButton;
    return (GetAsyncKeyState(VK_LBUTTON) & 0x8000) ? Qt::LeftButton : Qt::NoButton;
}

QString Desktop::textBetween(QPoint a, QPoint)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
        return {};
    const auto result = readRange({a.x(), a.y()});
    CoUninitialize();
    return result;
}
