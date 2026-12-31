#include "glossaryservice.h"
#include "core/log.h"
#include <algorithm>
#include <QSet>

GlossaryService::GlossaryService(const RequestFactory &factory, GlossaryRepository &repository)
    : factory(factory), repository(repository), resolver(factory)
{
    connect(&resolver, &GlossaryResolver::ready, this, &GlossaryService::resolveNext);
    connect(&resolver, &GlossaryResolver::changed, this, &GlossaryService::statusChanged);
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
    reload(language);
}

bool GlossaryService::reload(const QString &language)
{
    problem.clear();
    GlossarySnapshot loaded;
    const bool ok = repository.load(loaded, language);
    data = std::move(loaded);
    emit snapshotChanged();
    if (!ok)
        return reject("glossary.storage");
    emit statusChanged();
    return true;
}

QStringList GlossaryService::contexts(int termId) const
{
    return repository.contexts(data.active.id, data.language, termId);
}

Terminology GlossaryService::lookup(const QString &source) const
{
    auto result = data.lookup(source);
    if (!canDiscover())
        return result;
    // Legacy terms have evidence but no explicit definition. Keep it separate
    // from editable, exportable meanings and send it only once per headword.
    int budget = 1600;
    for (const auto &match : std::as_const(result.matches)) {
        if (budget < 80)
            break;
        if (match.translation.isEmpty() || !match.usage.meaning.isEmpty() || result.examples.contains(match.key()))
            continue;
        const auto *entry = data.effective(match.source);
        if (!entry->contextCount)
            continue;
        auto example = contexts(entry->id).value(0).left(std::min(240, budget));
        if (!example.isEmpty() && example.back().isHighSurrogate())
            example.chop(1);
        if (!example.isEmpty()) {
            result.examples.insert(match.key(), example);
            budget -= example.size();
        }
    }
    return result;
}

bool GlossaryService::reject(const char *message)
{
    problem = qtTrId(message);
    if (QLatin1String(message) == "glossary.storage")
        Log::write(Log::Warning, "glossary.storage_failed");
    emit statusChanged();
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
                               const QString &model, const QString &effort, const QString &rules,
                               const QList<SharedTerm> &initial, int contextSource)
{
    const auto title = name.trimmed();
    if ((id && id != data.active.id) || title.isEmpty() || title.size() > 80 || description.size() > 2000
        || rules.size() > GlossaryBook::maxRulesLength || threshold < 1 || threshold > 20 || model.size() > 160)
        return reject("glossary.invalid");
    for (const auto &book : std::as_const(data.books))
        if (book.id != id && book.name == title)
            return reject("glossary.duplicate");

    if (contextSource && (!id || contextSource == id || std::none_of(data.books.cbegin(), data.books.cend(),
            [contextSource](const auto &item) { return item.id == contextSource; })))
        return reject("glossary.invalid");
    GlossaryBook book{id, title, description.trimmed(), threshold};
    book.rules = rules.trimmed();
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
    const bool saved = afterWrite(repository.saveBook(book, initial, {contextSource, data.language}), true);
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

bool GlossaryService::saveTerm(int id, const QString &source, const QString &translation, const TermUsage &usage)
{
    const auto key = source.trimmed();
    const auto value = translation.trimmed();
    if (!data.active.id || !GlossaryTerm::validSource(key) || value.size() > 320)
        return reject("glossary.invalid");
    if (!usage.validFor(value))
        return reject("glossary.invalidSense");
    const GlossaryTerm *old = nullptr;
    for (const auto &term : data.entries()) {
        if (term.id == id)
            old = &term;
        else if (term.source == key)
            return reject("glossary.duplicate");
    }
    if (id && !old)
        return reject("glossary.invalid");
    const bool clear = old && (old->source != key || (value.isEmpty() && !old->translation.isEmpty()));
    return afterWrite(repository.saveTerm(data.active.id, data.language, {id, key, value, false, 0, usage}, clear), true);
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
    QSet<QString> seen;
    QList<TermObservation> accepted;
    for (const auto &item : observations) {
        const auto form = TermMatch::withoutPossessive(item.source);
        if (!GlossaryTerm::validSource(form) || TermMatch::find(source, form) < 0
            || item.context.trimmed().isEmpty() || item.context.size() > 480)
            continue;
        const auto *term = data.effective(form);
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
