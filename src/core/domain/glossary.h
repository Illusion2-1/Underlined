#pragma once

#include "terminology.h"
#include <QHash>

struct GlossaryBook {
    int id = 0;
    QString name;
    QString description;
    int threshold = 0;
    QHash<QString, QString> models;
    QString defaultModel;
};

struct GlossaryTerm {
    int id = 0;
    QString source;
    QString translation;
    bool automatic = false;
    int contextCount = 0;
};

struct GlossarySnapshot {
    QString language;
    QList<GlossaryBook> books;
    GlossaryBook active;
    QList<GlossaryTerm> entries;

    Terminology lookup(const QString &source) const;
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
