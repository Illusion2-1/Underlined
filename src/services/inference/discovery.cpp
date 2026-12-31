#include "discovery.h"
#include <QJsonArray>
#include <QSet>
#include <algorithm>
#include <utility>

namespace Inference {
namespace {
// Anchor an exception to one already matched span, never to a whole headword.
qsizetype uniquePosition(const QString &text, const QString &phrase)
{
    const auto at = TermMatch::find(text, phrase);
    return at >= 0 && TermMatch::find(text, phrase, at + 1) < 0 ? at : -1;
}
}

std::optional<DiscoveryResult> GlossaryDiscovery::collect(const Candidates &candidates,
                                                          TranslationConstraints constraints) const
{
    auto unmatched = source;
    auto matches = known;
    for (const auto &match : std::as_const(matches))
        unmatched.replace(match.offset, match.source.size(), QString(match.source.size(), QChar::Null));

    QList<TermObservation> observations;
    QSet<QString> seen, names;
    for (const auto &item : candidates.terms) {
        const auto term = TermMatch::withoutPossessive(item.source);
        const auto forms = TermMatch::forms(term);
        // A model cannot add unrelated terms or edit an existing translation.
        auto found = std::find_if(matches.cbegin(), matches.cend(), [&](const TermMatch &m) {
            return m.key() == term || forms.contains(m.source);
        });
        if (found == matches.cend()) {
            if (strategy == "reader" || (strategy != "innovator" && !item.confirmedName))
                continue;
            // A model may supply a lemma for a plural-only selection. Only
            // actual, unclaimed source spans can become new glossary keys.
            const auto firstNew = matches.size();
            QString key;
            for (const auto &form : forms) {
                for (auto at = TermMatch::find(unmatched, form); at >= 0;
                     at = TermMatch::find(unmatched, form, at + form.size())) {
                    if (key.isEmpty())
                        key = form;
                    matches.append({at, form, {}, key});
                    unmatched.replace(at, form.size(), QString(form.size(), QChar::Null));
                }
            }
            if (key.isEmpty())
                continue;
            found = matches.cbegin() + firstNew;
        }
        if (!found->translation.isEmpty() || seen.contains(found->key()))
            continue;
        if (item.context.isEmpty())
            return std::nullopt;
        seen.insert(found->key());
        if (item.confirmedName)
            names.insert(found->key());
        observations.append({found->source, item.context});
    }
    QSet<qsizetype> exceptions;
    QJsonArray otherSenses;
    for (const auto &sense : candidates.otherSenses) {
        const auto start = uniquePosition(source, sense.quote);
        const auto within = uniquePosition(sense.quote, sense.term);
        if (start < 0 || within < 0 || exceptions.contains(start + within))
            continue;
        const auto match = std::find_if(known.cbegin(), known.cend(), [&](const TermMatch &m) {
            return m.offset == start + within && m.source == sense.term;
        });
        if (match == known.cend() || match->translation.isEmpty() || sense.sense > match->usage.alternatives.size())
            continue;
        QJsonObject exception{{"term", match->source}, {"quote", sense.quote}};
        if (sense.sense) {
            auto text = match->usage.alternatives.at(sense.sense - 1).translation;
            if (text == match->key())
                text = match->source;
            if (!constraints.foreignScript(text)) {
                exception.insert("translation", text);
                ++constraints.required[text];
            }
        }
        exceptions.insert(match->offset);
        otherSenses.append(exception);
    }

    QJsonObject renderings, counts;
    QJsonArray pending, translate;
    for (const auto &match : std::as_const(matches)) {
        if (exceptions.contains(match.offset))
            continue;
        const auto text = match.rendering();
        if (!match.translation.isEmpty() && !constraints.foreignScript(text)) {
            renderings.insert(match.source, text);
            ++constraints.required[text];
        } else if (match.translation.isEmpty() && constraints.sourceTolerance == "names"
                   && names.contains(match.key())) {
            if (!pending.contains(match.source))
                pending.append(match.source);
            ++constraints.allowed[match.source];
        } else if (constraints.sourceTolerance != "unchecked" && !translate.contains(match.source)) {
            // In strict mode even a fixed original spelling must be localized for this request.
            translate.append(match.source);
        }
    }
    for (auto it = constraints.required.cbegin(); it != constraints.required.cend(); ++it)
        counts.insert(it.key(), it.value());
    QJsonObject reply{{"translations", renderings}, {"allowed_verbatim", pending},
                      {"translate_now", translate}, {"required_counts", counts}, {"other_senses", otherSenses}};
    if (!rules.isEmpty())
        reply.insert("translation_rules", rules);
    return DiscoveryResult{std::move(constraints), std::move(observations), reply, !matches.isEmpty()};
}
}
