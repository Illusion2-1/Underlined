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

// Only matches for the current selection travel with a foreground lookup.
struct Terminology {
    bool enabled = false;
    QString description;
    QList<TermMatch> matches;
};

// A separate background task carries summaries, never the full selection.
struct TermResolutionInput {
    QString description;
    QStringList contexts;
    QString model;
};
