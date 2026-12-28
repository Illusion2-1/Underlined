#include "glossaryservice.h"
#include "core/log.h"
#include <algorithm>
#include <QSet>

GlossaryService::GlossaryService(const RequestFactory &factory, GlossaryRepository &repository)
    : factory(factory), repository(repository), resolver(factory)
{
    connect(&resolver, &GlossaryResolver::ready, this, &GlossaryService::resolveNext);
    connect(&resolver, &GlossaryResolver::changed, this, &GlossaryService::changed);
    connect(&resolver, &GlossaryResolver::measured, this, &GlossaryService::measured);
    connect(&resolver, &GlossaryResolver::resolved, this, [this](const TermResolution &term) {
        if (!afterWrite(this->repository.resolve(term), false))
            resolver.markFailed(term.termId);
    });
}

void GlossaryService::configure(const Settings &next)
{
    resolver.cancel();
    settings = next;
    capabilities = factory.translationCapabilities(settings.translator);
    auto language = settings.language;
    if (capabilities.testFlag(Capability::Offline)) {
        language = settings.offlineModel.section('_', 1).toUpper();
        if (language == "EN")
            language = "EN-US";
    }
    if (reload(language))
        emit changed();
}

bool GlossaryService::reload(const QString &language)
{
    problem.clear();
    GlossarySnapshot loaded;
    const bool ok = repository.load(loaded, language);
    data = std::move(loaded);
    return ok || reject("glossary.storage");
}

QStringList GlossaryService::contexts(int termId) const
{
    return repository.contexts(data.active.id, data.language, termId);
}

bool GlossaryService::reject(const char *message)
{
    problem = qtTrId(message);
    if (QLatin1String(message) == "glossary.storage")
        Log::write(Log::Warning, "glossary.storage_failed");
    emit changed();
    return false;
}

bool GlossaryService::afterWrite(bool saved, bool manual)
{
    if (!saved)
        return reject("glossary.storage");
    const bool resume = manual && resolver.busy();
    const auto previous = data.active.id;
    if (manual) {
        resolver.cancel();
        emit edited();
    }
    if (!reload(data.language))
        return false;
    if (resume && previous == data.active.id)
        resolver.schedule();
    emit changed();
    return true;
}

bool GlossaryService::sharedTerms(QList<SharedTerm> &rows) const
{
    return data.active.id && repository.sharedTerms(data.active.id, rows);
}

QString GlossaryService::availableName(const QString &name) const
{
    QSet<QString> names;
    for (const auto &book : data.books)
        names.insert(book.name);
    QString candidate = name;
    for (int n = 2; names.contains(candidate); ++n) {
        const auto suffix = QStringLiteral(" (%1)").arg(n);
        auto prefix = name.left(80 - suffix.size());
        if (!prefix.isEmpty() && prefix.back().isHighSurrogate())
            prefix.chop(1);
        candidate = prefix.trimmed() + suffix;
    }
    return candidate;
}

bool GlossaryService::saveBook(int id, const QString &name, const QString &description, int threshold,
                               const QString &model, const QString &effort, const QList<SharedTerm> &initial)
{
    const auto title = name.trimmed();
    if ((id && id != data.active.id) || title.isEmpty() || title.size() > 80 || description.size() > 2000
        || threshold < 1 || threshold > 20 || model.size() > 160)
        return reject("glossary.invalid");
    for (const auto &book : std::as_const(data.books))
        if (book.id != id && book.name == title)
            return reject("glossary.duplicate");

    GlossaryBook book{id, title, description.trimmed(), threshold};
    if (canResolve()) {
        book.models.insert(settings.translator, model.trimmed());
        auto level = id ? data.active.reasoningEfforts.value(settings.translator) : QString{};
        if (canSetEffort() && !effort.isEmpty()) {
            if (effort != "default" && !Settings::effortLevels.contains(effort))
                return reject("glossary.invalid");
            level = effort == "default" ? QString{} : effort;
        }
        book.reasoningEfforts.insert(settings.translator, level);
    }
    const bool saved = afterWrite(repository.saveBook(book, initial), true);
    if (saved && id && canResolve())
        resolver.schedule();
    return saved;
}

bool GlossaryService::activate(int id)
{
    if (id && std::none_of(data.books.cbegin(), data.books.cend(),
                           [id](const auto &book) { return book.id == id; }))
        return reject("glossary.invalid");
    return afterWrite(repository.activate(id), true);
}

bool GlossaryService::removeBook(int id)
{
    return id && id == data.active.id && afterWrite(repository.removeBook(id), true);
}

bool GlossaryService::saveTerm(int id, const QString &source, const QString &translation)
{
    const auto key = source.trimmed();
    const auto value = translation.trimmed();
    if (!data.active.id || !GlossaryTerm::validSource(key) || value.size() > 320)
        return reject("glossary.invalid");
    const GlossaryTerm *old = nullptr;
    for (const auto &term : std::as_const(data.entries)) {
        if (term.id == id)
            old = &term;
        else if (term.source == key)
            return reject("glossary.duplicate");
    }
    if (id && !old)
        return reject("glossary.invalid");
    const bool clear = old && (old->source != key || (value.isEmpty() && !old->translation.isEmpty()));
    return afterWrite(repository.saveTerm(data.active.id, data.language, {id, key, value}, clear), true);
}

bool GlossaryService::removeTerm(int id)
{
    return data.active.id && afterWrite(repository.removeTerm(data.active.id, data.language, id), true);
}

void GlossaryService::record(const QString &source, const QList<TermObservation> &observations)
{
    if (!data.active.id || !canDiscover() || observations.isEmpty())
        return;
    // Validate the observed spelling against the actual selection, then route it
    // to the existing key. Both forms in one selection provide only one context.
    const auto index = data.formIndex();
    QSet<QString> seen;
    QList<TermObservation> accepted;
    for (const auto &item : observations) {
        const auto form = TermMatch::withoutPossessive(item.source);
        if (!GlossaryTerm::validSource(form) || TermMatch::find(source, form) < 0
            || item.context.trimmed().isEmpty() || item.context.size() > 480)
            continue;
        const auto *term = index.value(form);
        if (!term && settings.translationPolicy.strategy == "reader")
            continue;
        const auto key = term ? term->source : form;
        if (seen.contains(key) || (term && !term->translation.isEmpty()))
            continue;
        accepted.append({key, item.context});
        const auto variants = TermMatch::forms(key);
        for (const auto &variant : variants)
            seen.insert(variant);
    }
    if (accepted.isEmpty())
        return;
    if (afterWrite(repository.record(data.active.id, data.language, source, accepted), false) && canResolve())
        resolver.schedule();
}

void GlossaryService::retry()
{
    problem.clear();
    resolver.retry();
}

void GlossaryService::resolveNext()
{
    if (!data.active.id || !canResolve() || resolver.current())
        return;
    const auto *term = resolver.next(data);
    if (!term)
        return;
    Lookup query{View::Translation, term->source, settings, false};
    const auto summaries = contexts(term->id);
    if (summaries.size() < data.active.threshold) {
        reject("glossary.storage");
        return;
    }
    query.resolution = TermResolutionInput{data.active.description, summaries,
        data.active.models.value(settings.translator), data.active.reasoningEfforts.value(settings.translator),
        data.references(term->source, summaries)};
    resolver.start(query, {data.active.id, data.active.description, data.language, term->id, term->source, {}});
}
