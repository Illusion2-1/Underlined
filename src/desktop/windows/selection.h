#pragma once

#include <QString>

namespace WindowsSelection {
// A leaf may advertise TextPattern but return only a caret. The selection
// can belong to the document above it or to the focused web view.
template<class Element, class Reader>
QString read(Element start, Element end, Element focus, Reader &reader)
{
    if (!start || (focus && !reader.readable(focus)))
        return {};
    for (auto element : {start, end, focus}) {
        for (int depth = 0; element && depth < 12; ++depth) {
            if (!reader.readable(element))
                return {};
            const auto text = reader.selectedText(element);
            if (!text.trimmed().isEmpty())
                return text;
            element = reader.parent(element);
        }
    }
    return focus ? reader.copy() : QString{};
}

// Check while the clipboard is open. A sequence change alone can also
// come from an unrelated application or a clipboard manager.
inline bool copiedBySource(quint32 before, quint32 after, quint32 source, quint32 owner)
{
    return before && after && before != after && source && source == owner;
}
}
