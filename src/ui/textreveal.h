#pragma once

#include <QString>
#include <QList>

// Timestamps are in milliseconds. Each UTF-16 unit of a grapheme shares a start time.
struct TextReveal {
    QString text;
    QList<qreal> starts;
    qreal lastStart = 0;
    static constexpr int delay = 72;
    static constexpr int rise = 340;

    void revise(const QString &next, qint64 now);
    bool active(qint64 now) const { return !starts.isEmpty() && now < lastStart + delay + rise; }
};
