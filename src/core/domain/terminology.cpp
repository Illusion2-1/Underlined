#include "terminology.h"
#include <QHash>
#include <QJsonArray>
#include <QSet>

bool TermUsage::validFor(const QString &primary) const
{
    if (isEmpty())
        return true;
    if (primary.isEmpty() || meaning.size() > 240 || alternatives.size() > maxAlternatives)
        return false;
    QSet<QString> meanings{meaning}, translations{primary};
    for (const auto &sense : alternatives) {
        if (sense.meaning.isEmpty() || sense.meaning.size() > 240 || meanings.contains(sense.meaning)
            || sense.translation.isEmpty() || sense.translation.size() > 320 || translations.contains(sense.translation))
            return false;
        meanings.insert(sense.meaning);
        translations.insert(sense.translation);
    }
    return true;
}

QJsonObject TermUsage::toJson() const
{
    QJsonArray rows;
    for (const auto &sense : alternatives)
        rows.append(QJsonObject{{"meaning", sense.meaning}, {"translation", sense.translation}});
    return {{"meaning", meaning}, {"alternatives", rows}};
}

std::optional<TermUsage> TermUsage::parse(const QJsonObject &object)
{
    if (object.size() != 2 || !object["meaning"].isString() || !object["alternatives"].isArray()
        || object["alternatives"].toArray().size() > maxAlternatives)
        return std::nullopt;
    TermUsage usage{object["meaning"].toString().simplified()};
    for (const QJsonValue value : object["alternatives"].toArray()) {
        if (value.toObject().size() != 2 || !value["meaning"].isString() || !value["translation"].isString())
            return std::nullopt;
        usage.alternatives.append({value["meaning"].toString().simplified(), value["translation"].toString().trimmed()});
    }
    return usage;
}

namespace {
bool word(QChar ch)
{
    // Allow adjacent words in scripts that do not use separating spaces.
    const auto script = ch.script();
    return ch == '_' || (ch.isLetterOrNumber() && script != QChar::Script_Han
        && script != QChar::Script_Hiragana && script != QChar::Script_Katakana);
}

const QHash<QString, QStringList> &irregularForms()
{
    static const auto forms = [] {
        const QList<QStringList> groups{
            {"child", "children"}, {"person", "people"}, {"man", "men"}, {"woman", "women"},
            {"mouse", "mice"}, {"goose", "geese"}, {"foot", "feet"}, {"tooth", "teeth"},
            {"analysis", "analyses"}, {"basis", "bases"}, {"crisis", "crises"}, {"hypothesis", "hypotheses"},
            {"thesis", "theses"}, {"diagnosis", "diagnoses"}, {"axis", "axes"}, {"index", "indices", "indexes"},
            {"matrix", "matrices", "matrixes"}, {"vertex", "vertices"}, {"criterion", "criteria"},
            {"phenomenon", "phenomena"}, {"medium", "media"}, {"bacterium", "bacteria"},
            {"appendix", "appendices", "appendixes"}, {"formula", "formulas", "formulae"},
            {"schema", "schemas", "schemata"}, {"focus", "focuses", "foci"}, {"radius", "radii", "radiuses"},
            {"leaf", "leaves"}, {"life", "lives"}, {"knife", "knives"}, {"wolf", "wolves"},
            {"shelf", "shelves"}, {"half", "halves"}, {"elf", "elves"}, {"hero", "heroes"},
            {"dwarf", "dwarves", "dwarfs"}, {"thief", "thieves"}, {"self", "selves"}, {"echo", "echoes"},
            {"status", "statuses"}, {"bonus", "bonuses"}, {"campus", "campuses"}, {"virus", "viruses"},
            {"nexus", "nexuses"}, {"cactus", "cacti", "cactuses"}, {"bus", "buses"}, {"gas", "gases"},
            {"alias", "aliases"}, {"cache", "caches"}, {"quiz", "quizzes"}, {"movie", "movies"},
            {"cookie", "cookies"}, {"tie", "ties"}, {"pie", "pies"}
        };
        QHash<QString, QStringList> aliases;
        for (const auto &group : groups) {
            for (const auto &form : group) {
                auto others = group;
                others.removeOne(form);
                aliases.insert(form, others);
            }
        }
        return aliases;
    }();
    return forms;
}

QString regularForm(const QString &word)
{
    if (word.endsWith("ies") && word.size() > 3)
        return word.chopped(3) + "y";
    if (word.endsWith("sses") || word.endsWith("shes") || word.endsWith("ches")
        || word.endsWith("xes") || word.endsWith("zes"))
        return word.chopped(2);
    if (word.endsWith("ss") || word.endsWith("us") || word.endsWith("is")
        || word.endsWith("sh") || word.endsWith("ch") || word.endsWith('x') || word.endsWith('z'))
        return word + "es";
    if (word.endsWith('s'))
        return word.size() < 4 ? QString{} : word.chopped(1);
    if (word.endsWith('y') && !QStringLiteral("aeiou").contains(word[word.size() - 2]))
        return word.chopped(1) + "ies";
    return word + "s";
}
}

bool TermMatch::hasBoundaries(const QString &text, qsizetype at, qsizetype length)
{
    const auto end = at + length;
    return !(at && word(text[at]) && word(text[at - 1]))
        && !(end < text.size() && word(text[end - 1]) && word(text[end]));
}

qsizetype TermMatch::find(const QString &text, const QString &term, qsizetype from)
{
    if (term.isEmpty())
        return -1;
    for (auto at = text.indexOf(term, from); at >= 0; at = text.indexOf(term, at + 1))
        if (hasBoundaries(text, at, term.size()))
            return at;
    return -1;
}

QString TermMatch::withoutPossessive(const QString &term)
{
    if (term.endsWith("'s") || term.endsWith("’s"))
        return term.chopped(2);
    if (term.endsWith("s'") || term.endsWith("s’"))
        return term.chopped(1);
    return term;
}

QStringList TermMatch::forms(const QString &term)
{
    // Generate lookup aliases only. Never persist a guessed stem as a new term.
    // Inflect the last English word of a compound, preserving its prefix and case.
    auto start = term.size();
    while (start && term[start - 1].unicode() < 128 && term[start - 1].isLetter())
        --start;
    if (term.size() - start < 2 || (start && !term[start - 1].isSpace() && term[start - 1] != '-'))
        return {term};
    const auto prefix = term.left(start);
    const auto original = term.mid(start);
    const auto lower = original.toLower();
    const bool acronym = original == original.toUpper();
    if (acronym)
        return {term, term + "s"};
    if (original.endsWith('s') && original.size() > 2 && original.chopped(1) == original.chopped(1).toUpper())
        return {term, term.chopped(1)};

    static const QSet<QString> invariant{"news", "series", "species", "means", "physics", "mathematics",
        "economics", "analytics", "graphics", "equipment", "information", "software", "hardware",
        "sheep", "fish", "deer", "aircraft", "headquarters", "this", "his", "its", "was", "has"};
    if (invariant.contains(lower))
        return {term};
    auto others = irregularForms().value(lower);
    if (others.isEmpty()) {
        const auto form = regularForm(lower);
        if (form.isEmpty() || invariant.contains(form))
            return {term};
        others.append(form);
    }
    // Preserve internal capitals in identifiers such as PowerNodes.
    QStringList forms{term};
    for (const auto &other : std::as_const(others)) {
        qsizetype common = 0;
        while (common < lower.size() && common < other.size() && lower[common] == other[common])
            ++common;
        auto alias = original.left(common) + other.mid(common);
        if (!common && original.front().isUpper())
            alias[0] = alias[0].toUpper();
        forms.append(prefix + alias);
    }
    return forms;
}
