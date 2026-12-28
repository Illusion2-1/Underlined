#include "glossary.h"
#include <QMap>
#include <algorithm>

const GlossaryTerm *GlossarySnapshot::find(const QString &source) const
{
    const auto it = std::find_if(entries.cbegin(), entries.cend(),
                                 [&](const auto &entry) { return entry.source == source; });
    return it == entries.cend() ? nullptr : &*it;
}

Terminology GlossarySnapshot::lookup(const QString &source) const
{
    if (!active.id)
        return {};
    Terminology result{true, active.description};
    // Prefer the longest complete term at each offset and skip overlapping matches.
    QMap<qsizetype, TermMatch> found;
    for (const auto &entry : entries) {
        const auto &key = entry.source;
        for (auto at = TermMatch::find(source, key); at >= 0; at = TermMatch::find(source, key, at + 1)) {
            if (found.value(at).source.size() < key.size())
                found[at] = {at, key, entry.translation};
        }
    }
    qsizetype end = 0;
    for (const auto &match : std::as_const(found)) {
        if (match.offset >= end) {
            result.matches << match;
            end = match.offset + match.source.size();
        }
    }
    return result;
}
