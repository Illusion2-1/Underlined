#pragma once

#include "sqliteconnection.h"
#include "core/ports/glossaryrepository.h"
#include <QVariantList>

class SqliteGlossary final : public GlossaryRepository
{
public:
    bool load(GlossarySnapshot &snapshot, const QString &language) override;
    QStringList contexts(int bookId, const QString &language, int termId) const override;
    bool sharedTerms(int bookId, QList<SharedTerm> &terms) const override;
    bool saveBook(const GlossaryBook &book, const QList<SharedTerm> &initial = {},
                  const ContextCopy &copy = {}) override;
    bool activate(int bookId) override;
    bool removeBook(int bookId) override;
    bool saveTerm(int bookId, const QString &language, const GlossaryTerm &term,
                  bool clearContexts) override;
    bool removeTerm(int bookId, const QString &language, int termId) override;
    bool record(int bookId, const QString &language, const QString &source,
                const QList<TermObservation> &observations) override;
    bool resolve(const TermResolution &resolution) override;

private:
    bool initializeSchema();
    bool createModelTable();
    bool copyContexts(int target, const ContextCopy &copy);
    bool execute(const QString &sql, const QVariantList &values = {}) const;
    SqliteConnection connection;
};
