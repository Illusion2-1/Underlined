#include "progress.h"
#include <QCoreApplication>
#include <QRegularExpression>

namespace Inference {
bool Progress::announce(const QString &name)
{
    if (tools.contains(name))
        return false;
    tools.append(name);
    return true;
}

bool Progress::addSummary(const QString &fragment, bool reset)
{
    thinking = true;
    if (reset) {
        heading.clear();
        headingComplete = false;
    }
    if (headingComplete)
        return false;

    for (const auto ch : fragment) {
        if (heading.isEmpty() && ch.isSpace())
            continue;
        if (ch == '\n' || ch == '\r' || ch == QChar::LineSeparator || ch == QChar::ParagraphSeparator) {
            headingComplete = true;
            break;
        }
        heading += ch;
        if (heading.size() >= 120 || (heading.size() > 4 && heading.startsWith("**") && heading.endsWith("**"))) {
            headingComplete = true;
            break;
        }
    }
    return true;
}

QStringList Progress::progress(int turn) const
{
    auto title = heading.simplified();
    static const QRegularExpression markers(R"(^[ #*_]+|[ *_]+$)");
    title.remove(markers);
    if (!title.isEmpty() && title.back().isHighSurrogate())
        title.chop(1);
    QStringList lines;
    if (!title.isEmpty())
        lines.append(qtTrId("result.thinking") + " " + title);
    else if (thinking && tools.isEmpty())
        lines.append(qtTrId("result.thinking"));
    for (const auto &name : tools)
        lines.append(qtTrId("result.tool") + " #" + QString::number(turn) + " · " + name);
    return lines;
}
}
