#pragma once

#include "terminology.h"
#include <QHash>

struct GlossaryBook {
    int id = 0;
    QString name;
    QString description;
    int threshold = 0;
    QHash<QString, QString> models;
    QHash<QString, QString> reasoningEfforts;
};

struct GlossaryTerm {
    int id = 0;
    QString source;
    QString translation;
    bool automatic = false;
    int contextCount = 0;
    static bool validSource(const QString &source);
};

// Portable rows have a target language and no database identity or selection history.
struct SharedTerm {
    QString language;
    QString source;
    QString translation;
    bool automatic = false;
};

struct GlossarySnapshot {
    QString language;
    QList<GlossaryBook> books;
    GlossaryBook active;
    QList<GlossaryTerm> entries;

    // The pointers refer to entries in this snapshot.
    QHash<QString, const GlossaryTerm *> formIndex() const;
    Terminology lookup(const QString &source) const;
    QMap<QString, QString> references(const QString &source, const QStringList &contexts) const;
    const GlossaryTerm *find(const QString &source) const;
};

struct TermResolution {
    int bookId;
    QString description;
    QString language;
    int termId;
    QString source;
    QString translation;
};
