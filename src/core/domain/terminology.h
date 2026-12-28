#pragma once

#include <QMap>
#include <QStringList>

struct TermMatch {
    qsizetype offset = 0;
    QString source; // Exact span in this selection, including inflection.
    QString translation; // Empty while collecting context.
    QString headword; // Original glossary key, which need not occur literally.
    static QStringList forms(const QString &term);
    static QString withoutPossessive(const QString &term);
    // The caller has already matched a nonempty span of the original text.
    static bool hasBoundaries(const QString &text, qsizetype at, qsizetype length);
    static qsizetype find(const QString &text, const QString &term, qsizetype from = 0);
    QString key() const { return headword.isEmpty() ? source : headword; }
    QString rendering() const { return translation.isEmpty() || translation == key() ? source : translation; }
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
    QString reasoningEffort;
    QMap<QString, QString> references;
};
