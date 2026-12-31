#include "desktop/desktop.h"
#include "selection.h"
#include <QDeadlineTimer>
#include <QScopeGuard>
#include <cwchar>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>
#include <windows.h>
#include <ole2.h>
#include <wrl/client.h>
#include <initguid.h>
#include <uiautomation.h>

namespace {
using Microsoft::WRL::ComPtr;
using Element = ComPtr<IUIAutomationElement>;

HWND focusedWindow()
{
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    return GetGUIThreadInfo(0, &info) ? info.hwndFocus : nullptr;
}

DWORD processId(HWND window)
{
    DWORD id = 0;
    if (window)
        GetWindowThreadProcessId(window, &id);
    return id;
}

// Materialize the old formats before copying. A delayed OLE data object can
// stop serving its contents as soon as the clipboard owner changes.
struct ClipboardBackup {
    using Block = std::unique_ptr<std::remove_pointer_t<HGLOBAL>, decltype(&GlobalFree)>;
    std::vector<std::pair<UINT, Block>> formats;
    DWORD sequence = 0;

    bool save(HWND window)
    {
        QDeadlineTimer deadline(100);
        while (!OpenClipboard(window)) {
            if (deadline.hasExpired())
                return false;
            Sleep(10);
        }
        const auto close = qScopeGuard([] { CloseClipboard(); });
        const auto object = RegisterClipboardFormatW(L"DataObject");
        const auto metadata = RegisterClipboardFormatW(L"Ole Private Data");
        SIZE_T remaining = 32 * 1024 * 1024;
        UINT format = 0;
        for (;;) {
            SetLastError(ERROR_SUCCESS);
            format = EnumClipboardFormats(format);
            if (!format) {
                if (GetLastError() != ERROR_SUCCESS || (formats.empty() && CountClipboardFormats() != 0))
                    return false;
                sequence = GetClipboardSequenceNumber();
                return sequence != 0;
            }
            // OLE bookkeeping belongs to the old owner. Windows can
            // synthesize CF_BITMAP from the device-independent bitmap.
            if (format == object || format == metadata ||
                (format == CF_BITMAP && IsClipboardFormatAvailable(CF_DIB)))
                continue;
            // Leave private, owner-rendered and GDI handle formats alone.
            if (format == CF_BITMAP || format == CF_METAFILEPICT || format == CF_PALETTE ||
                format == CF_ENHMETAFILE || (format >= CF_OWNERDISPLAY && format < 0xc000))
                return false;
            const auto data = GetClipboardData(format);
            const auto size = data ? GlobalSize(data) : 0;
            if (!size || size > remaining)
                return false;
            Block copy(OleDuplicateData(data, CLIPFORMAT(format), GMEM_MOVEABLE), GlobalFree);
            if (!copy)
                return false;
            formats.emplace_back(format, std::move(copy));
            remaining -= size;
        }
    }

    void restore()
    {
        if (!EmptyClipboard())
            return;
        for (auto &[format, data] : formats) {
            if (SetClipboardData(format, data.get()))
                data.release();
        }
    }
};

QString clipboardText()
{
    const auto data = GetClipboardData(CF_UNICODETEXT);
    if (!data)
        return {};
    const auto length = qMin<SIZE_T>(GlobalSize(data) / sizeof(wchar_t), 8001);
    const auto *text = static_cast<const wchar_t *>(GlobalLock(data));
    if (!text)
        return {};
    const auto unlock = qScopeGuard([data] { GlobalUnlock(data); });
    const auto *end = std::wmemchr(text, L'\0', length);
    return QString::fromWCharArray(text, end ? SIZE_T(end - text) : length);
}

bool sendCopy()
{
    // Don't combine with a held shortcut, or release the user's modifiers.
    for (int key : {VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN, VK_LBUTTON, int('C')}) {
        if (GetAsyncKeyState(key) & 0x8000)
            return false;
    }
    INPUT keys[4]{};
    for (auto &key : keys)
        key.type = INPUT_KEYBOARD;
    keys[0].ki.wVk = keys[3].ki.wVk = VK_CONTROL;
    keys[1].ki.wVk = keys[2].ki.wVk = 'C';
    keys[2].ki.dwFlags = keys[3].ki.dwFlags = KEYEVENTF_KEYUP;
    const auto sent = SendInput(4, keys, sizeof(INPUT));
    if (sent > 0 && sent < 4) {
        // Release only keys that the partial send left down.
        const int firstUp = sent == 2 ? 2 : 3;
        SendInput(4 - firstUp, keys + firstUp, sizeof(INPUT));
    }
    return sent == 4;
}

struct Reader {
    HWND window;
    HWND focus;
    ComPtr<IUIAutomationTreeWalker> tree;
    // Leave time for a delayed copy and restoration before the parent
    // terminates a stalled reader at four seconds.
    QDeadlineTimer copyBy{2200};

    bool active() const
    {
        return GetForegroundWindow() == window && focusedWindow() == focus;
    }

    bool readable(const Element &element) const
    {
        BOOL password = FALSE;
        return SUCCEEDED(element->get_CurrentIsPassword(&password)) && !password;
    }

    Element parent(const Element &element) const
    {
        Element parent;
        if (tree)
            tree->GetParentElement(element.Get(), &parent);
        return parent;
    }

    QString selectedText(const Element &element) const
    {
        ComPtr<IUIAutomationTextPattern> pattern;
        ComPtr<IUIAutomationTextRangeArray> selection;
        ComPtr<IUIAutomationTextRange> range;
        int count = 0;
        if (FAILED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_IUIAutomationTextPattern,
                   reinterpret_cast<void **>(pattern.GetAddressOf()))) || !pattern ||
            FAILED(pattern->GetSelection(&selection)) || !selection ||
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

    QString copy() const
    {
        const auto source = processId(window);
        if (!source || processId(focus) != source || GetAncestor(focus, GA_ROOT) != window ||
            !active() || copyBy.hasExpired())
            return {};
        // Ctrl+C can interrupt a running command in a console.
        wchar_t name[128]{};
        GetClassNameW(window, name, 128);
        if (std::wcscmp(name, L"ConsoleWindowClass") == 0 ||
            std::wcscmp(name, L"CASCADIA_HOSTING_WINDOW_CLASS") == 0)
            return {};

        // EmptyClipboard needs a real owner for SetClipboardData to succeed.
        const auto owner = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE,
                                           nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!owner)
            return {};
        const auto destroy = qScopeGuard([owner] { DestroyWindow(owner); });
        ClipboardBackup backup;
        if (!backup.save(owner))
            return {};
        if (GetClipboardSequenceNumber() != backup.sequence || !active() || copyBy.hasExpired() || !sendCopy())
            return {};
        QDeadlineTimer deadline(600);
        while (!deadline.hasExpired()) {
            Sleep(10);
            if (GetClipboardSequenceNumber() == backup.sequence || !OpenClipboard(owner))
                continue;
            const auto close = qScopeGuard([] { CloseClipboard(); });
            if (!WindowsSelection::copiedBySource(backup.sequence, GetClipboardSequenceNumber(), source,
                                                  processId(GetClipboardOwner())))
                return {};
            // Read and restore under the same lock so a later copy always wins.
            const auto text = clipboardText();
            backup.restore();
            return text;
        }
        return {};
    }
};
}

QString Desktop::textBetween(QPoint start, QPoint end)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
        return {};
    const auto cleanup = qScopeGuard([] { CoUninitialize(); });

    const POINT a{start.x(), start.y()}, b{end.x(), end.y()};
    Reader reader{GetForegroundWindow(), focusedWindow(), {}};
    if (!reader.window || GetAncestor(WindowFromPoint(a), GA_ROOT) != reader.window)
        return {};
    ComPtr<IUIAutomation> automation;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IUIAutomation, reinterpret_cast<void **>(automation.GetAddressOf()))))
        return {};
    automation->get_ControlViewWalker(&reader.tree);
    Element first, last, focused;
    automation->ElementFromPoint(a, &first);
    if (GetAncestor(WindowFromPoint(b), GA_ROOT) == reader.window) {
        automation->ElementFromPoint(b, &last);
        automation->GetFocusedElement(&focused);
    }
    const auto text = WindowsSelection::read(first, last, focused, reader);
    return reader.active() ? text : QString{};
}
