#pragma once

#include "core/ports/glossaryrepository.h"
#include <QVariantList>
#include <functional>

class SqliteGlossary final : public GlossaryRepository
{
public:
    SqliteGlossary();
    ~SqliteGlossary() override;
    Q_DISABLE_COPY(SqliteGlossary)

    bool load(GlossarySnapshot &snapshot, const QString &language) override;
    QStringList contexts(int bookId, const QString &language, int termId) const override;
    bool sharedTerms(int bookId, QList<SharedTerm> &terms) const override;
    bool saveBook(const GlossaryBook &book, const QList<SharedTerm> &initial = {}) override;
    bool activate(int bookId) override;
    bool removeBook(int bookId) override;
    bool saveTerm(int bookId, const QString &language, const GlossaryTerm &term,
                  bool clearContexts) override;
    bool removeTerm(int bookId, const QString &language, int termId) override;
    bool record(int bookId, const QString &language, const QString &source,
                const QList<TermObservation> &observations) override;
    bool resolve(const TermResolution &resolution) override;

private:
    bool open();
    bool initializeSchema();
    bool createModelTable();
    bool execute(const QString &sql, const QVariantList &values = {}) const;
    bool transaction(const std::function<bool()> &action);
    const QString connection;
};
