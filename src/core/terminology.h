#pragma once

#include <QStringList>

struct TermMatch {
    qsizetype offset = 0;
    QString source;
    QString translation; // Empty while collecting context.
    static qsizetype find(const QString &text, const QString &term, qsizetype from = 0);
    QString rendering() const { return translation.isEmpty() ? source : translation; }
};

struct TermObservation {
    QString source;
    QString context;

    bool operator==(const TermObservation &other) const
    {
        return source == other.source && context == other.context;
    }
};

// Only the matching terms travel with a selection. Resolution is a separate,
// single-term task and carries summaries instead of the original selection.
struct Terminology {
    bool enabled = false;
    QString description;
    QList<TermMatch> matches;
    QStringList contexts;
    QString model;
    bool resolving() const { return !contexts.isEmpty(); }
};
