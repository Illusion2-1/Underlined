#pragma once

#include "glossaryresolver.h"
#include "core/ports/glossaryrepository.h"

class GlossaryService final : public QObject
{
    Q_OBJECT
public:
    GlossaryService(const RequestFactory &factory, GlossaryRepository &repository);
    void configure(const Settings &settings, bool canInfer);
    const GlossarySnapshot &snapshot() const { return data; }
    bool canInfer() const { return inference; }
    int resolving() const { return resolver.current(); }
    bool failed() const { return resolver.hasFailures(); }
    QString error() const { return problem.isEmpty() ? resolver.error() : problem; }
    QStringList contexts(int termId) const;
    bool saveBook(int id, const QString &name, const QString &description, int threshold,
                  const QString &provider, const QString &model);
    bool activate(int id);
    bool removeBook(int id);
    bool saveTerm(int id, const QString &source, const QString &translation);
    bool removeTerm(int id);
    void retry();

    Terminology lookup(const QString &source) const { return data.lookup(source); }
    void record(const QString &source, const QList<TermObservation> &observations);

signals:
    void changed();
    void edited();
    void measured(RequestUsage usage);

private:
    bool reload(const QString &language);
    bool afterWrite(bool saved, bool manual);
    bool reject(const char *message);
    void resolveNext();

    GlossaryRepository &repository;
    GlossarySnapshot data;
    Settings settings;
    bool inference = false;
    QString problem;
    GlossaryResolver resolver;
};
