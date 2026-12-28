#include "terminology.h"

namespace {
bool word(QChar ch)
{
    // Allow adjacent words in scripts that do not use separating spaces.
    const auto script = ch.script();
    return ch == '_' || (ch.isLetterOrNumber() && script != QChar::Script_Han
        && script != QChar::Script_Hiragana && script != QChar::Script_Katakana);
}
}

qsizetype TermMatch::find(const QString &text, const QString &term, qsizetype from)
{
    if (term.isEmpty())
        return -1;
    for (auto at = text.indexOf(term, from); at >= 0; at = text.indexOf(term, at + 1)) {
        const auto end = at + term.size();
        if ((at && word(term.front()) && word(text[at - 1]))
            || (end < text.size() && word(term.back()) && word(text[end])))
            continue;
        return at;
    }
    return -1;
}
