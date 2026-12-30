#pragma once

#include <QStringList>

namespace Inference {
class Progress
{
public:
    bool announce(const QString &name);
    bool addSummary(const QString &fragment, bool reset = false);
    bool hasSummary() const { return !heading.isEmpty(); }
    QStringList progress(int turn) const;

protected:
    bool thinking = false;

private:
    QStringList tools;
    QString heading;
    bool headingComplete = false;
};
}
