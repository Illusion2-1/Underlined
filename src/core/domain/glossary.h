#pragma once

#include "terminology.h"
#include <QHash>

struct GlossaryBook {
    static constexpr int maxRulesLength = 2000;
    int id = 0;
    QString name;
    QString description;
    int threshold = 0;
    QHash<QString, QString> models;
    QHash<QString, QString> reasoningEfforts;
    QString rules;
};

struct GlossaryTerm {
    int id = 0;
    QString source;
    QString translation;
    bool automatic = false;
    int contextCount = 0;
    TermUsage usage;
    static bool validSource(const QString &source);
};

// Portable rows have a target language and no database identity or selection history.
struct SharedTerm {
    QString language;
    QString source;
    QString translation;
    bool automatic = false;
    TermUsage usage;
};

struct GlossarySnapshot {
    QString language;
    QList<GlossaryBook> books;
    GlossaryBook active;

    void setEntries(QList<GlossaryTerm> entries);
    const QList<GlossaryTerm> &entries() const { return rows; }
    // Unlike find(), this resolves inflections and conflicts between spellings.
    const GlossaryTerm *effective(const QString &form) const;
    Terminology lookup(const QString &source) const;
    QMap<QString, QString> references(const QString &source, const QStringList &contexts) const;
    const GlossaryTerm *find(const QString &source) const;

private:
    template<class Visitor>
    void scan(const QString &text, Visitor visit) const;

    // Copies of a snapshot may share storage. Never cache pointers into a QList.
    QList<GlossaryTerm> rows;
    QHash<QString, qsizetype> byForm;
    QHash<QChar, QList<qsizetype>> lengthsByInitial;
};

struct TermResolution {
    int bookId;
    QString description;
    QString language;
    int termId;
    QString source;
    QString translation;
    TermUsage usage;
};
