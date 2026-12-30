#include "glossaryresolver.h"

GlossaryResolver::GlossaryResolver(const RequestFactory &factory) : factory(factory)
{
    queue.setSingleShot(true);
    connect(&queue, &QTimer::timeout, this, &GlossaryResolver::ready);
}

void GlossaryResolver::cancel()
{
    queue.stop();
    job.reset();
    resolving = 0;
    failure.clear();
    failed.clear();
}

void GlossaryResolver::retry()
{
    failed.clear();
    failure.clear();
    emit changed();
    schedule();
}

void GlossaryResolver::schedule()
{
    // Never start another network operation on the foreground completion stack.
    if (!job)
        queue.start(0);
}

const GlossaryTerm *GlossaryResolver::next(const GlossarySnapshot &snapshot) const
{
    for (const auto &term : snapshot.entries()) {
        if (term.translation.isEmpty() && !failed.contains(term.id)
            && term.contextCount >= snapshot.active.threshold && snapshot.effective(term.source) == &term)
            return &term;
    }
    return nullptr;
}

void GlossaryResolver::markFailed(int id)
{
    failed.insert(id);
    emit changed();
}

void GlossaryResolver::start(const Lookup &query, TermResolution target)
{
    auto created = factory.create(query);
    if (!created || !*created) {
        failure = created ? qtTrId("error.create") : created.error();
        return markFailed(target.termId);
    }
    job = std::move(*created);
    resolving = target.termId;
    connect(job.get(), &Requester::finished, this,
            [this, target, service = query.settings.translator](LookupResult result) mutable {
        auto usage = job->usage();
        usage.service = service;
        job.release()->deleteLater();
        resolving = 0;
        target.translation = result ? result->translation.trimmed() : QString{};
        if (result)
            target.usage = result->termUsage;
        usage.failed = target.translation.isEmpty() || target.translation.size() > 320
            || !target.usage.validFor(target.translation);
        if (usage.failed) {
            failure = result ? qtTrId("error.translationArgs") : result.error();
            markFailed(target.termId);
        } else {
            emit resolved(target);
        }
        schedule();
        emit measured(usage);
    }, Qt::SingleShotConnection);
    emit changed();
    if (job)
        job->start();
}
