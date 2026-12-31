#include "glossary.h"
#include <QSet>
#include <algorithm>
#include <functional>
#include <utility>

bool GlossaryTerm::validSource(const QString &source)
{
    return !source.isEmpty() && source.size() <= 160 && !source.contains('\n') && !source.contains('\r');
}

const GlossaryTerm *GlossarySnapshot::find(const QString &source) const
{
    const auto it = std::find_if(rows.cbegin(), rows.cend(),
                                 [&](const auto &entry) { return entry.source == source; });
    return it == rows.cend() ? nullptr : &*it;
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

void GlossarySnapshot::setEntries(QList<GlossaryTerm> entries)
{
    rows = std::move(entries);
    byForm.clear();
    lengthsByInitial.clear();
    byForm.reserve(rows.size() * 2);
    for (qsizetype i = 0; i < rows.size(); ++i) {
        const auto &entry = rows.at(i);
        const auto forms = TermMatch::forms(entry.source);
        for (const auto &form : forms) {
            const auto it = byForm.constFind(form);
            if (it != byForm.cend()) {
                if (preferred(entry, rows.at(it.value()), form))
                    byForm.insert(form, i);
                continue;
            }
            byForm.insert(form, i);
            if (!form.isEmpty()) {
                auto &lengths = lengthsByInitial[form.front()];
                if (!lengths.contains(form.size()))
                    lengths.append(form.size());
            }
        }
    }
    for (auto &lengths : lengthsByInitial)
        std::sort(lengths.begin(), lengths.end(), std::greater<>());
}

const GlossaryTerm *GlossarySnapshot::effective(const QString &form) const
{
    const auto it = byForm.constFind(form);
    return it == byForm.cend() ? nullptr : &rows.at(it.value());
}

// Visit whole forms longest first. A consumed span skips all overlapping starts.
template<class Visitor>
void GlossarySnapshot::scan(const QString &source, Visitor visit) const
{
    for (qsizetype at = 0; at < source.size(); ++at) {
        const auto lengths = lengthsByInitial.constFind(source.at(at));
        if (lengths == lengthsByInitial.cend())
            continue;
        for (const auto length : lengths.value()) {
            if (length > source.size() - at)
                continue;
            // Borrow the input only for the hash probe. Results own the indexed key.
            const auto it = byForm.constFind(QString::fromRawData(source.constData() + at, length));
            if (it == byForm.cend() || !TermMatch::hasBoundaries(source, at, length))
                continue;
            if (visit(at, it.key(), it.value())) {
                at += length - 1;
                break;
            }
        }
    }
}

Terminology GlossarySnapshot::lookup(const QString &source) const
{
    if (!active.id)
        return {};
    Terminology result{true, active.description};
    result.rules = active.rules;
    scan(source, [&](qsizetype at, const QString &form, qsizetype row) {
        const auto &entry = rows.at(row);
        result.matches.append({at, form, entry.translation, entry.source, entry.usage});
        return true;
    });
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
    // Include nested terms in references even if a longer match won in the translation.
    QList<int> priority(rows.size(), 3);
    const auto mention = [&](const QString &text, int rank) {
        scan(text, [&](qsizetype, const QString &, qsizetype row) {
            priority[row] = std::min(priority.at(row), rank);
            return false;
        });
    };
    mention(source, 0);
    mention(summary, 1);

    QList<const GlossaryTerm *> ranked[3];
    for (qsizetype i = 0; i < rows.size(); ++i) {
        const auto &term = rows.at(i);
        if (term.translation.isEmpty() || term.source == source || effective(term.source) != &term)
            continue;
        int rank = priority.at(i);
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
