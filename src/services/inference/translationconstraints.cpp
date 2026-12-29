#include "translationconstraints.h"
#include "core/domain/terminology.h"
#include <algorithm>

namespace Inference {
bool TranslationConstraints::foreignScript(const QString &text) const
{
    if (sourceTolerance == "unchecked" || language.isEmpty())
        return false;
    const bool chinese = language.startsWith("ZH");
    const bool japanese = language == "JA";
    const bool korean = language == "KO";
    auto alphabet = QChar::Script_Latin;
    if (language == "RU" || language == "UK" || language == "BG")
        alphabet = QChar::Script_Cyrillic;
    else if (language == "AR")
        alphabet = QChar::Script_Arabic;
    else if (language == "EL")
        alphabet = QChar::Script_Greek;
    const auto codepoints = text.toUcs4();
    for (const auto ch : codepoints) {
        if (!QChar::isLetter(ch))
            continue;
        const auto script = QChar::script(ch);
        if (script == QChar::Script_Han && (chinese || japanese || korean))
            continue;
        if (japanese && (script == QChar::Script_Katakana || script == QChar::Script_Hiragana
                         || ch == 0x30fc))
            continue;
        if (korean && script == QChar::Script_Hangul)
            continue;
        if (!chinese && !japanese && !korean && script == alphabet)
            continue;
        return true;
    }
    return false;
}

namespace {
// Claim longer spans first so a compound cannot also satisfy its component.
bool consume(QString &remaining, const QMap<QString, int> &counts, bool mandatory)
{
    auto renderings = counts.keys();
    std::sort(renderings.begin(), renderings.end(), [](const QString &a, const QString &b) {
        return a.size() > b.size();
    });
    for (const auto &text : renderings) {
        qsizetype from = 0;
        for (int n = counts.value(text); n > 0; --n) {
            const auto at = TermMatch::find(remaining, text, from);
            if (at < 0) {
                if (mandatory)
                    return false;
                break;
            }
            remaining.replace(at, text.size(), QString(text.size(), QChar::Null));
            from = at + text.size();
        }
    }
    return true;
}
}

TranslationConstraints::Issue TranslationConstraints::check(const QString &translation) const
{
    auto remaining = translation;
    if (!consume(remaining, required, true))
        return Issue::Missing;
    consume(remaining, allowed, false);
    return foreignScript(remaining) ? Issue::Source : Issue::None;
}
}
