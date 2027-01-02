#pragma once

#include <QList>
#include <QObject>
#include <optional>

namespace WindowsSelection {
Q_NAMESPACE
// The helper reports only a fixed exit code. stdout is reserved for text.
enum class Failure {
    no_selection = 1, automation_unavailable, source_changed, protected_control,
    focus_unavailable, copy_deadline, console_window, clipboard_busy, clipboard_backup,
    clipboard_changed, shortcut_held, copy_rejected, copy_timeout, clipboard_empty,
    clipboard_unreadable, clipboard_unsupported, clipboard_too_large, clipboard_other_writer,
    clipboard_restore
};
Q_ENUM_NS(Failure)

inline const char *errorId(Failure failure)
{
    switch (failure) {
    case Failure::clipboard_busy: return "error.clipboardBusy";
    case Failure::clipboard_unsupported: return "error.clipboardUnsupported";
    case Failure::clipboard_too_large: return "error.clipboardTooLarge";
    case Failure::clipboard_backup:
    case Failure::clipboard_unreadable: return "error.clipboardBackup";
    case Failure::clipboard_changed:
    case Failure::clipboard_other_writer: return "error.clipboardChanged";
    case Failure::clipboard_restore: return "error.clipboardRestore";
    default: return "error.windowsSelection";
    }
}

enum class Access { Readable, Gone, Blocked, Unavailable };

// Read one extra character so the normal 8,000 character check can reject
// oversized selections. Never return just one page if a later range fails.
constexpr int readLimit = 8001;
template<class ReadRange>
QString rangeText(int count, ReadRange readRange)
{
    if (count < 1 || count > 64)
        return {};
    QString text;
    for (int index = 0; index < count; ++index) {
        const auto part = readRange(index, readLimit - int(text.size()));
        if (part.isNull())
            return {};
        if (part.isEmpty())
            continue;
        if (!text.isEmpty() && !text.back().isSpace() && !part.front().isSpace())
            text += '\n';
        text += part;
        if (text.size() >= readLimit)
            return text.left(readLimit);
    }
    return text;
}

// A leaf may advertise TextPattern but return only a caret. The selection
// can belong to the document above it or to the focused web view.
template<class Point, class Reader>
QString read(Point start, Point end, Reader &reader)
{
    for (int attempt = 0; ; ++attempt) {
        if (!reader.active())
            return reader.fail(Failure::source_changed);
        if (!reader.contains(start)) {
            if (attempt || !reader.canRetry())
                return reader.fail(Failure::source_changed);
            reader.waitForPage();
            continue;
        }
        auto first = reader.at(start);
        // Dragging past a page edge can put the pointer over another app.
        // Ignore that hit, but still query the original window's focus.
        auto last = reader.contains(end) ? reader.at(end) : decltype(first){};
        auto focus = reader.focusedElement();
        const auto focusState = focus ? reader.access(focus) : Access::Gone;
        if (focusState == Access::Blocked)
            return reader.fail(Failure::protected_control);
        bool unavailable = focusState == Access::Unavailable;
        for (auto element : {first, last, focus}) {
            if (unavailable)
                break;
            for (int depth = 0; element && depth < 12; ++depth) {
                const auto state = reader.access(element);
                if (state == Access::Blocked)
                    return reader.fail(Failure::protected_control);
                if (state != Access::Readable) {
                    unavailable = state == Access::Unavailable;
                    break;
                }
                const auto text = reader.selectedText(element);
                if (!text.trimmed().isEmpty())
                    return text;
                element = reader.parent(element);
            }
        }
        // Reacquire the page after a redraw, without sending Ctrl+C twice.
        if (attempt == 0 && reader.canRetry()) {
            reader.waitForPage();
            continue;
        }
        if (unavailable)
            return reader.fail(Failure::automation_unavailable);
        if (!focus || reader.access(focus) != Access::Readable)
            return reader.fail(Failure::focus_unavailable);
        return reader.copy();
    }
}

// Keep each advertised representation in its original order. For example,
// a document may supply both ANSI and Unicode text alongside a picture.
template<class Read, class Save>
bool backupFormats(const QList<quint32> &formats, Read read, Save save, Failure &failure)
{
    quint64 remaining = 32 * 1024 * 1024;
    for (const auto format : formats) {
        const auto [data, size] = read(format);
        if (!size || size > remaining) {
            failure = size ? Failure::clipboard_too_large : Failure::clipboard_unreadable;
            return false;
        }
        if (!save(format, data)) {
            failure = Failure::clipboard_backup;
            return false;
        }
        remaining -= size;
    }
    return true;
}

// An editor embedded in a host window may run in a separate process.
// Only trust the foreground window and its verified focused child.
struct CopySource {
    quint32 window;
    quint32 focus;

    bool accepts(quint32 writer) const
    {
        return window && focus && (writer == window || writer == focus);
    }
};

// Called with the clipboard open. A missing result means release the lock
// and poll again. A new owner can defer rendering until we request text.
template<class Clipboard>
std::optional<QString> pollCopy(Clipboard &clipboard, CopySource source, bool waitForText, Failure &failure)
{
    const auto writer = clipboard.writer();
    if (!writer || clipboard.unchanged())
        return std::nullopt;
    if (!source.accepts(writer)) {
        failure = Failure::clipboard_other_writer;
        return QString{};
    }
    const auto text = clipboard.text();
    const auto sequence = clipboard.currentSequence();
    if (sequence == clipboard.sequence)
        return std::nullopt;
    if (!clipboard.sequence || !sequence || writer != clipboard.writer()) {
        failure = Failure::clipboard_changed;
        return QString{};
    }
    // The source can clear the clipboard before publishing its text.
    if (text.isEmpty() && waitForText)
        return std::nullopt;
    if (!clipboard.restore()) {
        failure = Failure::clipboard_restore;
        return QString{};
    }
    if (text.trimmed().isEmpty()) {
        failure = Failure::clipboard_empty;
        return QString{};
    }
    return text;
}
}
