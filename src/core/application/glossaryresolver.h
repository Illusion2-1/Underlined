#pragma once

#include "core/domain/glossary.h"
#include "core/ports/requestfactory.h"
#include <QSet>
#include <QTimer>

// A single background queue, independent of the foreground selection.
class GlossaryResolver final : public QObject
{
    Q_OBJECT
public:
    explicit GlossaryResolver(const RequestFactory &factory);
    void cancel();
    void retry();
    void schedule();
    const GlossaryTerm *next(const GlossarySnapshot &snapshot) const;
    void start(const Lookup &query, TermResolution target);
    void markFailed(int id);

    bool busy() const { return queue.isActive() || job; }
    int current() const { return resolving; }
    bool hasFailures() const { return !failed.isEmpty(); }
    QString error() const { return failure; }

signals:
    void ready();
    void changed();
    void resolved(const TermResolution &term);
    void measured(RequestUsage usage);

private:
    const RequestFactory &factory;
    QTimer queue;
    std::unique_ptr<Requester> job;
    int resolving = 0;
    QSet<int> failed;
    QString failure;
};
