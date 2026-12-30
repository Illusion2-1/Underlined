#pragma once

#include "core/domain/glossary.h"

struct ContextCopy {
    int from = 0;
    QString language;
};

// Each mutation is atomic. Summaries are fetched separately for matched terms.
class GlossaryRepository
{
public:
    virtual ~GlossaryRepository() = default;
    virtual bool load(GlossarySnapshot &snapshot, const QString &language) = 0;
    virtual QStringList contexts(int bookId, const QString &language, int termId) const = 0;
    virtual bool sharedTerms(int bookId, QList<SharedTerm> &terms) const = 0;
    // Imported terms may only be provided when creating a new book.
    virtual bool saveBook(const GlossaryBook &book, const QList<SharedTerm> &initial = {},
                          const ContextCopy &copy = {}) = 0;
    virtual bool activate(int bookId) = 0;
    virtual bool removeBook(int bookId) = 0;
    virtual bool saveTerm(int bookId, const QString &language, const GlossaryTerm &term,
                          bool clearContexts) = 0;
    virtual bool removeTerm(int bookId, const QString &language, int termId) = 0;
    virtual bool record(int bookId, const QString &language, const QString &source,
                        const QList<TermObservation> &observations) = 0;
    virtual bool resolve(const TermResolution &resolution) = 0;
};
