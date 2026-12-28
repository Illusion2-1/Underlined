#include "glossary.h"
#include <QSet>
#include <algorithm>

bool GlossaryTerm::validSource(const QString &source)
{
    return !source.isEmpty() && source.size() <= 160 && !source.contains('\n') && !source.contains('\r');
}

const GlossaryTerm *GlossarySnapshot::find(const QString &source) const
{
    const auto it = std::find_if(entries.cbegin(), entries.cend(),
                                 [&](const auto &entry) { return entry.source == source; });
    return it == entries.cend() ? nullptr : &*it;
}

namespace {
bool preferred(const GlossaryTerm &next, const GlossaryTerm &previous, const QString &form)
{
    if (next.translation.isEmpty() != previous.translation.isEmpty())
        return !next.translation.isEmpty();
    if (next.automatic != previous.automatic)
        return !next.automatic;
    // Keep explicit exceptions. For conflicting legacy automatic entries, use
    // the first established spelling consistently without deleting user data.
    if (!next.automatic && !next.translation.isEmpty() && (next.source == form || previous.source == form))
        return next.source == form;
    return next.id < previous.id;
}
}

QHash<QString, const GlossaryTerm *> GlossarySnapshot::formIndex() const
{
    QHash<QString, const GlossaryTerm *> index;
    index.reserve(entries.size() * 2);
    for (const auto &entry : entries) {
        const auto forms = TermMatch::forms(entry.source);
        for (const auto &form : forms) {
            auto &winner = index[form];
            if (!winner || preferred(entry, *winner, form))
                winner = &entry;
        }
    }
    return index;
}

Terminology GlossarySnapshot::lookup(const QString &source) const
{
    if (!active.id)
        return {};
    Terminology result{true, active.description};
    const auto index = formIndex();
    QMap<qsizetype, QString> found;
    for (auto it = index.cbegin(); it != index.cend(); ++it) {
        const auto &form = it.key();
        for (auto at = TermMatch::find(source, form); at >= 0; at = TermMatch::find(source, form, at + 1)) {
            auto &hit = found[at];
            if (form.size() > hit.size())
                hit = form;
        }
    }
    qsizetype end = 0;
    for (auto it = found.cbegin(); it != found.cend(); ++it) {
        if (it.key() < end)
            continue;
        const auto &form = it.value();
        const auto *entry = index.value(form);
        result.matches.append({it.key(), form, entry->translation, entry->source});
        end = it.key() + form.size();
    }
    return result;
}

QMap<QString, QString> GlossarySnapshot::references(const QString &source, const QStringList &contexts) const
{
    // Prefer component terms, then names mentioned in the summaries, then
    // siblings sharing a meaningful word. References are hints, not output constraints.
    const auto summary = contexts.join('\n');
    QSet<QString> words;
    const auto parts = QString(source).replace('-', ' ').split(' ', Qt::SkipEmptyParts);
    for (const auto &part : parts) {
        const auto lower = part.toLower();
        if (part.size() < 3 || lower == "the" || lower == "and" || lower == "for")
            continue;
        const auto forms = TermMatch::forms(part);
        for (const auto &form : forms)
            words.insert(form);
    }
    QList<const GlossaryTerm *> ranked[3];
    const auto index = formIndex();
    for (const auto &term : entries) {
        if (term.translation.isEmpty() || term.source == source || index.value(term.source) != &term)
            continue;
        const auto forms = TermMatch::forms(term.source);
        int rank = 3;
        for (const auto &form : forms) {
            if (index.value(form) != &term)
                continue;
            if (TermMatch::find(source, form) >= 0)
                rank = 0;
            else if (TermMatch::find(summary, form) >= 0)
                rank = std::min(rank, 1);
        }
        // Older summaries may mention a name only in the target language.
        if (rank == 3 && term.translation.size() >= 2 && TermMatch::find(summary, term.translation) >= 0)
            rank = 1;
        if (rank == 3) {
            for (const auto &word : std::as_const(words))
                if (TermMatch::find(term.source, word) >= 0) {
                    rank = 2;
                    break;
                }
        }
        if (rank < 3)
            ranked[rank].append(&term);
    }
    QMap<QString, QString> result;
    qsizetype budget = 1000;
    for (const auto &group : ranked) {
        for (const auto *term : group) {
            const auto size = term->source.size() + term->translation.size();
            if (size <= budget) {
                result.insert(term->source, term->translation);
                budget -= size;
                if (result.size() == 8)
                    return result;
            }
        }
    }
    return result;
}
