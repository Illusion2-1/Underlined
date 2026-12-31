#pragma once

#include "glossaryresolver.h"
#include "core/ports/glossaryrepository.h"

class GlossaryService final : public QObject
{
    Q_OBJECT
public:
    GlossaryService(const RequestFactory &factory, GlossaryRepository &repository);
    void configure(const Settings &settings);
    const GlossarySnapshot &snapshot() const { return data; }
    bool canDiscover() const { return capabilities.testFlag(Capability::GlossaryDiscovery); }
    bool canResolve() const { return capabilities.testFlag(Capability::GlossaryResolution); }
    bool canSetEffort() const { return canResolve() && capabilities.testFlag(Capability::ReasoningEffort); }
    int resolving() const { return resolver.current(); }
    bool failed() const { return resolver.hasFailures(); }
    QString error() const { return problem.isEmpty() ? resolver.error() : problem; }
    QStringList contexts(int termId) const;
    bool sharedTerms(QList<SharedTerm> &rows) const;
    QString availableName(const QString &name) const;
    bool saveBook(int id, const QString &name, const QString &description, int threshold,
                  const QString &model, const QString &effort = {}, const QString &rules = {},
                  const QList<SharedTerm> &initial = {}, int contextSource = 0);
    bool activate(int id);
    bool removeBook(int id);
    bool saveTerm(int id, const QString &source, const QString &translation, const TermUsage &usage = {});
    bool removeTerm(int id);
    void retry();

    Terminology lookup(const QString &source) const;
    void record(const QString &source, const QList<TermObservation> &observations);

signals:
    void snapshotChanged();
    void statusChanged();
    void edited();
    void measured(RequestUsage usage);

private:
    bool reload(const QString &language);
    bool afterWrite(bool saved, bool manual);
    bool reject(const char *message);
    void resolveNext();

    const RequestFactory &factory;
    GlossaryRepository &repository;
    GlossarySnapshot data;
    Settings settings;
    Capabilities capabilities;
    QString problem;
    GlossaryResolver resolver;
};
