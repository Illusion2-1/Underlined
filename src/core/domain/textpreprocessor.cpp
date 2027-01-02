#include "textpreprocessor.h"
#include <QCoreApplication>
#include <QRegularExpression>

namespace {
constexpr int scriptLimit = 4096;

bool readLiteral(QStringView &args, QString &value)
{
    args = args.trimmed();
    if (!args.startsWith('"'))
        return false;
    for (qsizetype i = 1; i < args.size(); ++i) {
        auto ch = args[i];
        if (ch == '"') {
            args = args.sliced(i + 1).trimmed();
            return true;
        }
        if (ch == '\\') {
            if (++i == args.size())
                return false;
            ch = args[i];
            if (ch == 'n')
                ch = '\n';
            else if (ch == 't')
                ch = '\t';
            else if (ch != '\\' && ch != '"')
                return false;
        }
        value += ch;
    }
    return false;
}

QString joinLines(const QString &text, bool tight)
{
    QString joined;
    bool paragraph = false;
    for (const auto &line : QStringView(text).split('\n')) {
        const auto content = line.trimmed();
        if (content.isEmpty()) {
            paragraph = true;
            continue;
        }
        if (!joined.isEmpty()) {
            if (paragraph)
                joined += "\n\n";
            else if (!tight)
                joined += ' ';
        }
        joined += content;
        paragraph = false;
    }
    return joined;
}

// Bound expansion before allocating it, including across successive rules.
bool replaceLiteral(QString &text, const QString &from, const QString &to, qsizetype expansionLimit)
{
    const QStringView source(text);
    QString output;
    qsizetype start = 0;
    for (auto pos = source.indexOf(from); pos >= 0; pos = source.indexOf(from, start)) {
        if (output.size() + pos - start + to.size() > expansionLimit)
            return false;
        output += source.sliced(start, pos - start);
        output += to;
        start = pos + from.size();
    }
    if (output.size() + source.size() - start > expansionLimit)
        return false;
    output += source.sliced(start);
    text = std::move(output);
    return true;
}
}

tl::expected<TextPreprocessor, QString> TextPreprocessor::parse(const QString &script)
{
    if (script.size() > scriptLimit)
        return tl::make_unexpected(qtTrId("preprocess.limit"));
    TextPreprocessor program;
    int number = 0;
    for (const auto &raw : script.split('\n')) {
        ++number;
        const auto line = raw.trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        if (program.rules.size() >= 64)
            return tl::make_unexpected(qtTrId("preprocess.limit"));
        if (line == "join")
            program.rules.append({Join, {}, {}});
        else if (line == "join-tight")
            program.rules.append({JoinTight, {}, {}});
        else if (line == "dehyphenate")
            program.rules.append({Dehyphenate, {}, {}});
        else if (line == "squeeze")
            program.rules.append({Squeeze, {}, {}});
        else if (line.startsWith("replace ") || line.startsWith("replace\t")) {
            auto args = QStringView(line).sliced(8);
            Rule rule{Replace, {}, {}};
            const bool first = readLiteral(args, rule.from) && !rule.from.isEmpty() && args.startsWith(',');
            if (first)
                args = args.sliced(1);
            if (!first || !readLiteral(args, rule.to) || !args.isEmpty())
                return tl::make_unexpected(qtTrId("preprocess.replaceError").replace("%1", QString::number(number)));
            program.rules.append(std::move(rule));
        } else {
            return tl::make_unexpected(qtTrId("preprocess.unknown").replace("%1", QString::number(number)));
        }
    }
    return program;
}

tl::expected<QString, TextPreprocessor::Rejection> TextPreprocessor::apply(const QString &input) const
{
    auto text = input.trimmed();
    if (text.isEmpty())
        return tl::make_unexpected(Rejection{"empty", qtTrId("error.empty")});
    if (rules.isEmpty())
        return text;

    text.replace("\r\n", "\n").replace('\r', '\n').replace(QChar::LineSeparator, '\n')
        .replace(QChar::ParagraphSeparator, QStringLiteral("\n\n"));
    static const QRegularExpression brokenWord(R"((?<=\p{L})[-\x{ad}]\h*\n\h*(?=\p{Ll}))");
    static const QRegularExpression horizontalSpace(R"(\h+)");
    // Bound runaway replacement scripts relative to the selection, independent
    // of model capacity. Plain selections are never truncated.
    const auto expansionLimit = qMax<qsizetype>(scriptLimit, text.size()) * 16;
    for (const auto &rule : rules) {
        switch (rule.operation) {
        case Join:
        case JoinTight:
            text = joinLines(text, rule.operation == JoinTight);
            break;
        case Dehyphenate:
            text.remove(brokenWord);
            break;
        case Squeeze:
            text.replace(horizontalSpace, " ");
            break;
        case Replace:
            if (!replaceLiteral(text, rule.from, rule.to, expansionLimit))
                return tl::make_unexpected(Rejection{"too_long", qtTrId("preprocess.tooLong")});
            break;
        }
    }
    text = text.trimmed();
    if (text.isEmpty())
        return tl::make_unexpected(Rejection{"empty", qtTrId("preprocess.empty")});
    return text;
}
