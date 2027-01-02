#include "desktop/desktop.h"
#include "selection.h"
#include <QDeadlineTimer>
#include <QScopeGuard>
#include <cwchar>
#include <utility>
#include <vector>
#include "clipboarddata.h"
#include <wrl/client.h>
#include <initguid.h>
#include <uiautomation.h>

namespace {
using Microsoft::WRL::ComPtr;
using WindowsSelection::Failure;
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
    std::vector<std::pair<UINT, WindowsSelection::ClipboardData>> formats;
    DWORD sequence = 0;
    HWND previousOwner = nullptr;

    DWORD writer() const { return processId(GetClipboardOwner()); }
    DWORD currentSequence() const { return GetClipboardSequenceNumber(); }
    QString text() const;

    bool unchanged() const
    {
        return sequence == currentSequence() && previousOwner == GetClipboardOwner();
    }

    bool save(HWND window, Failure &failure)
    {
        QDeadlineTimer deadline(250);
        for (int attempt = 0; ; ++attempt) {
            failure = Failure::clipboard_busy;
            while (!OpenClipboard(window)) {
                if (deadline.hasExpired())
                    return false;
                Sleep(10);
            }
            {
                const auto close = qScopeGuard([] { CloseClipboard(); });
                if (attempt && !unchanged()) {
                    failure = Failure::clipboard_changed;
                    return false;
                }
                previousOwner = GetClipboardOwner();
                const bool saved = snapshot(failure);
                sequence = currentSequence();
                if (!sequence) {
                    failure = Failure::clipboard_backup;
                    return false;
                }
                if (saved)
                    return true;
            }
            // A delayed renderer can be temporarily unavailable. Release
            // the clipboard and discard the partial backup before retrying.
            if (attempt || failure != Failure::clipboard_unreadable || deadline.remainingTime() < 30)
                return false;
            formats.clear();
            Sleep(30);
        }
    }

    bool snapshot(Failure &failure)
    {
        failure = Failure::clipboard_backup;
        const auto object = RegisterClipboardFormatW(L"DataObject");
        const auto metadata = RegisterClipboardFormatW(L"Ole Private Data");
        // GetClipboardData can render or synthesize more formats. Finish
        // enumeration before requesting any of them.
        QList<quint32> required;
        UINT format = 0;
        for (;;) {
            SetLastError(ERROR_SUCCESS);
            format = EnumClipboardFormats(format);
            if (!format) {
                if (GetLastError() != ERROR_SUCCESS)
                    return false;
                break;
            }
            // OLE bookkeeping belongs to the old owner. Windows can
            // synthesize CF_BITMAP from the device-independent bitmap.
            if (format == object || format == metadata ||
                (format == CF_BITMAP && IsClipboardFormatAvailable(CF_DIB)))
                continue;
            // A private or owner-display format can depend on the original
            // owner. Never replace it with a partial text-only snapshot.
            if (format == CF_BITMAP || (format >= CF_OWNERDISPLAY && format < 0xc000)) {
                failure = Failure::clipboard_unsupported;
                return false;
            }
            required.append(format);
        }

        if (required.isEmpty() && CountClipboardFormats() != 0)
            return false;
        const auto read = [](UINT id) {
            const auto data = GetClipboardData(id);
            return std::make_pair(data, WindowsSelection::clipboardDataSize(id, data));
        };
        const auto store = [this](UINT id, HANDLE data) {
            auto copy = WindowsSelection::duplicateClipboardData(id, data);
            if (!copy)
                return false;
            formats.emplace_back(id, std::move(copy));
            return true;
        };
        return WindowsSelection::backupFormats(required, read, store, failure);
    }

    bool restore()
    {
        if (!EmptyClipboard())
            return false;
        bool complete = true;
        for (auto &[format, data] : formats) {
            if (SetClipboardData(format, data.get()))
                data.release();
            else
                complete = false;
        }
        return complete;
    }
};

QString ClipboardBackup::text() const
{
    const auto data = GetClipboardData(CF_UNICODETEXT);
    if (!data)
        return {};
    const auto length = qMin<SIZE_T>(GlobalSize(data) / sizeof(wchar_t), WindowsSelection::readLimit);
    const auto *text = static_cast<const wchar_t *>(GlobalLock(data));
    if (!text)
        return {};
    const auto unlock = qScopeGuard([data] { GlobalUnlock(data); });
    const auto *end = std::wmemchr(text, L'\0', length);
    return QString::fromWCharArray(text, end ? SIZE_T(end - text) : length);
}

bool shortcutHeld()
{
    // Don't combine with a held shortcut, or release the user's modifiers.
    for (int key : {VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN, int('C')}) {
        if (GetAsyncKeyState(key) & 0x8000)
            return true;
    }
    return false;
}

bool sendCopy()
{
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
    Failure &failure;
    ComPtr<IUIAutomation> automation;
    ComPtr<IUIAutomationTreeWalker> tree;
    // Leave time for a delayed copy and restoration before the parent
    // terminates a stalled reader at four seconds.
    QDeadlineTimer copyBy{2200};

    QString fail(Failure reason) const
    {
        failure = reason;
        return {};
    }

    bool active() const
    {
        return GetForegroundWindow() == window && focusedWindow() == focus;
    }

    bool contains(POINT point) const
    {
        return GetAncestor(WindowFromPoint(point), GA_ROOT) == window;
    }

    Element at(POINT point) const
    {
        Element element;
        automation->ElementFromPoint(point, &element);
        return element;
    }

    Element focusedElement() const
    {
        Element element;
        if (focus && GetAncestor(focus, GA_ROOT) == window && active())
            automation->GetFocusedElement(&element);
        return element;
    }

    bool canRetry() const { return copyBy.remainingTime() > 1600; }
    void waitForPage() const { Sleep(120); }

    WindowsSelection::Access access(const Element &element) const
    {
        using WindowsSelection::Access;
        BOOL password = FALSE;
        const auto result = element->get_CurrentIsPassword(&password);
        if (result == HRESULT(UIA_E_ELEMENTNOTAVAILABLE))
            return Access::Gone;
        if (FAILED(result))
            return Access::Unavailable;
        return password ? Access::Blocked : Access::Readable;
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
        int count = 0;
        if (FAILED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_IUIAutomationTextPattern,
                   reinterpret_cast<void **>(pattern.GetAddressOf()))) || !pattern ||
            FAILED(pattern->GetSelection(&selection)) || !selection ||
            FAILED(selection->get_Length(&count)))
            return {};
        return WindowsSelection::rangeText(count, [&](int index, int limit) -> QString {
            ComPtr<IUIAutomationTextRange> range;
            if (FAILED(selection->GetElement(index, &range)) || !range)
                return {};
            BSTR text = nullptr;
            if (FAILED(range->GetText(limit, &text)) || !text)
                return {};
            const auto value = QString::fromWCharArray(text, SysStringLen(text));
            SysFreeString(text);
            return value;
        });
    }

    QString copy() const
    {
        const WindowsSelection::CopySource source{processId(window), processId(focus)};
        if (!source.window || !source.focus || GetAncestor(focus, GA_ROOT) != window)
            return fail(Failure::focus_unavailable);
        if (!active())
            return fail(Failure::source_changed);
        if (copyBy.hasExpired())
            return fail(Failure::copy_deadline);
        // Ctrl+C can interrupt a running command in a console.
        wchar_t name[128]{};
        GetClassNameW(window, name, 128);
        if (std::wcscmp(name, L"ConsoleWindowClass") == 0 ||
            std::wcscmp(name, L"CASCADIA_HOSTING_WINDOW_CLASS") == 0)
            return fail(Failure::console_window);

        QDeadlineTimer release(300);
        while (shortcutHeld()) {
            if (release.hasExpired())
                return fail(Failure::shortcut_held);
            if (!active())
                return fail(Failure::source_changed);
            Sleep(10);
        }

        // EmptyClipboard needs a real owner for SetClipboardData to succeed.
        const auto owner = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE,
                                           nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!owner)
            return fail(Failure::clipboard_backup);
        const auto destroy = qScopeGuard([owner] { DestroyWindow(owner); });
        ClipboardBackup backup;
        if (!backup.save(owner, failure))
            return {};
        // A web view can change its focused field without changing HWND.
        const auto current = focusedElement();
        if (!current || access(current) != WindowsSelection::Access::Readable)
            return fail(Failure::focus_unavailable);
        if (!backup.unchanged())
            return fail(Failure::clipboard_changed);
        if (!active() || GetAncestor(focus, GA_ROOT) != window ||
            processId(window) != source.window || processId(focus) != source.focus ||
            (GetAsyncKeyState(VK_LBUTTON) & 0x8000))
            return fail(Failure::source_changed);
        if (copyBy.hasExpired())
            return fail(Failure::copy_deadline);
        if (shortcutHeld() || !sendCopy())
            return fail(Failure::copy_rejected);
        QDeadlineTimer deadline(900);
        while (!deadline.hasExpired()) {
            Sleep(10);
            if (backup.unchanged() || !OpenClipboard(owner))
                continue;
            const auto close = qScopeGuard([] { CloseClipboard(); });
            // Read and restore under the same lock so a later copy always wins.
            if (auto text = WindowsSelection::pollCopy(backup, source, deadline.remainingTime() > 30, failure))
                return *text;
        }
        return fail(Failure::copy_timeout);
    }
};
}

QString Desktop::textBetween(QPoint start, QPoint end, WindowsSelection::Failure &failure)
{
    failure = Failure::automation_unavailable;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
        return {};
    const auto cleanup = qScopeGuard([] { CoUninitialize(); });

    Reader reader{GetForegroundWindow(), focusedWindow(), failure, {}, {}};
    if (!reader.window)
        return reader.fail(Failure::source_changed);
    if (!reader.focus) {
        reader.waitForPage();
        reader.focus = focusedWindow();
    }
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IUIAutomation, reinterpret_cast<void **>(reader.automation.GetAddressOf()))))
        return {};
    reader.automation->get_ControlViewWalker(&reader.tree);
    const auto text = WindowsSelection::read(POINT{start.x(), start.y()}, POINT{end.x(), end.y()}, reader);
    return reader.active() ? text : reader.fail(Failure::source_changed);
}
