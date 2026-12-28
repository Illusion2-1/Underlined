#pragma once

#include "core/domain/glossary.h"

// Each mutation is atomic. Summaries are fetched separately for one visible term.
class GlossaryRepository
{
public:
    virtual ~GlossaryRepository() = default;
    virtual bool load(GlossarySnapshot &snapshot, const QString &language) = 0;
    virtual QStringList contexts(int bookId, const QString &language, int termId) const = 0;
    // Each submitted model key updates the model and reasoning effort for that provider.
    virtual bool saveBook(const GlossaryBook &book) = 0;
    virtual bool activate(int bookId) = 0;
    virtual bool removeBook(int bookId) = 0;
    virtual bool saveTerm(int bookId, const QString &language, const GlossaryTerm &term,
                          bool clearContexts) = 0;
    virtual bool removeTerm(int bookId, const QString &language, int termId) = 0;
    virtual bool record(int bookId, const QString &language, const QString &source,
                        const QList<TermObservation> &observations) = 0;
    virtual bool resolve(const TermResolution &resolution) = 0;
};
