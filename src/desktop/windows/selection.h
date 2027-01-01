#pragma once

#include <QObject>

namespace WindowsSelection {
Q_NAMESPACE
// The helper reports only a fixed exit code. stdout is reserved for text.
enum class Failure {
    no_selection = 1, automation_unavailable, source_changed, protected_control,
    focus_unavailable, copy_deadline, console_window, clipboard_busy, clipboard_backup,
    clipboard_changed, shortcut_held, copy_rejected, copy_timeout, clipboard_empty
};
Q_ENUM_NS(Failure)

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

// Check while the clipboard is open. A sequence change alone can also
// come from an unrelated application or a clipboard manager.
inline bool copiedBySource(quint32 before, quint32 after, quint32 source, quint32 owner)
{
    return before && after && before != after && source && source == owner;
}
}
