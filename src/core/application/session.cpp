#include "session.h"
#include "glossaryservice.h"
#include "core/domain/textpreprocessor.h"
#include "core/log.h"

namespace {
const char *viewName(View view)
{
    return view == View::Translation ? "translation" : "dictionary";
}

void logResult(QJsonObject fields, const RequestUsage &usage, qint64 elapsed, bool retryable)
{
    fields["elapsed_ms"] = elapsed;
    fields["sent_bytes"] = usage.sent;
    fields["received_bytes"] = usage.received;
    if (usage.httpStatus >= 0) {
        fields["requests"] = usage.requests;
        fields["http_status"] = usage.httpStatus;
        fields["network_error"] = usage.networkError;
    }
    if (usage.tokens >= 0)
        fields["tokens"] = usage.tokens;
    if (usage.failed) {
        fields["retryable"] = retryable;
        if (usage.failureReason)
            fields["reason"] = usage.failureReason;
        Log::write(Log::Warning, "lookup.failed", fields);
    } else {
        fields["translation"] = usage.characters > 0 || usage.imageTranslated;
        fields["dictionary"] = usage.dictionary;
        Log::write(Log::Info, "lookup.finished", fields);
    }
}
}

Session::Session(Capture &capture, const RequestFactory &factory, GlossaryService *glossary)
    : capture(capture), factory(factory), glossary(glossary)
{
    if (glossary) {
        // The requester owns its snapshot. Never commit observations collected
        // before a manual edit into the new glossary.
        connect(glossary, &GlossaryService::edited, this, [this] { query.glossary = {}; });
        connect(glossary, &GlossaryService::measured, this, &Session::measured);
    }
    connect(&capture, &Capture::cancelled, this, [this](quint64 id) {
        if (id != generation)
            return;
        Log::write(Log::Debug, "capture.cancelled", {{"session", sessionId}});
        dismiss();
    });
    connect(&capture, &Capture::reading, this, [this](quint64 id, QPoint position) {
        if (id != generation || phase != Phase::Selecting)
            return;
        anchor = position;
        phase = Phase::Reading;
        const auto selectionMs = phaseTimer.restart();
        Log::write(Log::Debug, "capture.reading", {{"session", sessionId}, {"selection_ms", selectionMs}});
        emit status(qtTrId("status.reading"));
    });
    connect(&capture, &Capture::finished, this, [this](quint64 id, TextResult result) {
        if (id != generation || phase != Phase::Reading) {
            Log::write(Log::Debug, "capture.result_ignored", {{"session", qint64(id)},
                       {"reason", id != generation ? "stale" : "unexpected_phase"}});
            return;
        }
        if (!result) {
            Log::write(Log::Warning, "capture.failed", {{"session", sessionId}, {"elapsed_ms", phaseTimer.elapsed()}});
            return show(result.error(), ResultState::Failed);
        }
        if (captureMode == CaptureMode::Image)
            return show(qtTrId("error.image"), ResultState::Failed);
        const auto program = TextPreprocessor::parse(query.settings.preprocessingScript);
        if (!program)
            return show(program.error(), ResultState::Failed);
        const auto text = program->apply(*result);
        if (!text) {
            Log::write(Log::Warning, "capture.rejected", {{"session", sessionId}, {"reason", text.error().reason}});
            return show(text.error().message, ResultState::Failed);
        }
        Log::write(Log::Debug, "capture.finished", {{"session", sessionId}, {"utf16_units", text->size()},
                   {"elapsed_ms", phaseTimer.elapsed()}});
        query.text = *text;
        lookup();
    });
    connect(&capture, &Capture::imageReady, this, [this](quint64 id, QByteArray jpeg) {
        if (id != generation || phase != Phase::Reading || captureMode != CaptureMode::Image)
            return;
        if (jpeg.isEmpty() || jpeg.size() > 8 * 1024 * 1024)
            return show(qtTrId("error.image"), ResultState::Failed);
        query.jpeg = std::move(jpeg);
        lookup();
    });
}

void Session::begin(CaptureMode mode, const Settings &settings, std::shared_ptr<HistoryReader> history)
{
    dismiss();
    sessionId = generation;
    phaseTimer.start();
    Log::write(Log::Info, "session.started", {{"session", sessionId},
               {"mode", mode == CaptureMode::Text ? "text" : mode == CaptureMode::Image ? "image" : "ocr"}});
    captureMode = mode;
    phase = Phase::Selecting;
    query = {View::Translation, {}, settings};
    if (settings.history.permitsSearch())
        query.history = std::move(history);
    capabilities = factory.translationCapabilities(settings.translator);
    if (mode == CaptureMode::Image && !capabilities.testFlag(Capability::ImageInput))
        return show(qtTrId("error.service"), ResultState::Failed);
    emit status(mode == CaptureMode::Text ? qtTrId("status.text") : qtTrId("status.ocr"));
    capture.start(generation, mode, settings.ocrLanguages);
}

void Session::invalidate(const char *reason)
{
    draft.clear();
    progress.clear();
    const auto id = generation++;
    if (active) {
        Log::write(Log::Info, "lookup.cancelled", {{"session", sessionId}, {"request", qint64(id)},
                   {"trace", active->traceId}, {"reason", reason}, {"elapsed_ms", phaseTimer.elapsed()}});
        active.reset();
    }
}

void Session::dismiss()
{
    invalidate("dismissed");
    if (phase != Phase::Idle)
        Log::write(Log::Info, "session.dismissed", {{"session", sessionId}});
    phase = Phase::Idle;
    pendingBoth = false;
    capture.cancel();
    query = {};
    cache = {};
    emit hidden();
    emit status({});
}

bool Session::switchable() const
{
    return !query.text.isEmpty() && !capabilities.testFlag(Capability::Offline);
}

void Session::toggle()
{
    if (!switchable())
        return;
    query.view = query.view == View::Translation ? View::Dictionary : View::Translation;
    Log::write(Log::Debug, "session.view_changed", {{"session", sessionId}, {"view", viewName(query.view)}});
    if (phase == Phase::Waiting && pendingBoth) {
        Log::write(Log::Debug, "lookup.reused", {{"session", sessionId}, {"request", qint64(generation)}});
        return waiting();
    }
    invalidate("view_changed");
    lookup();
}

void Session::retry()
{
    if (phase != Phase::Retryable)
        return;
    Log::write(Log::Info, "lookup.retry", {{"session", sessionId}, {"view", viewName(query.view)}});
    if (active && active->canResume()) {
        const auto id = generation;
        phase = Phase::Waiting;
        phaseTimer.start();
        waiting();
        if (generation == id && active && phase == Phase::Waiting)
            active->start();
        return;
    }
    active.reset();
    draft.clear();
    ++generation;
    lookup();
}

void Session::lookup()
{
    const bool translating = query.view == View::Translation;
    if (translating ? !cache.translation.isEmpty() : !cache.entries.isEmpty()) {
        Log::write(Log::Debug, "lookup.cache_hit", {{"session", sessionId}, {"view", viewName(query.view)}});
        return show(translating ? cache.translation : QString{});
    }
    pendingBoth = query.wantsBoth(capabilities);
    QJsonObject context{{"session", sessionId}, {"request", qint64(generation)},
                        {"task", pendingBoth ? "both" : viewName(query.view)}};
    Log::write(Log::Debug, "lookup.preparing", context);
    phaseTimer.start();
    query.glossary = translating && glossary && query.jpeg.isEmpty() ? glossary->lookup(query.text) : Terminology{};
    auto request = factory.create(query);
    query.initial = false;
    if (!request || !*request) {
        context["view"] = viewName(query.view);
        context["elapsed_ms"] = phaseTimer.elapsed();
        Log::write(request ? Log::Error : Log::Warning, "lookup.create_failed", context);
        return show(request ? qtTrId("error.create") : request.error(), ResultState::Failed);
    }
    const auto id = generation;
    phase = Phase::Waiting;
    active = std::move(*request);
    const auto service = translating ? query.settings.translator : query.settings.dictionary;
    context["service"] = service;
    context["trace"] = active->traceId;
    Log::write(Log::Info, "lookup.started", context);
    phaseTimer.start();
    if (translating && query.history) {
        connect(active.get(), &Requester::historySearched, this, [this, id](const HistoryReport &report) {
            if (id == generation && phase == Phase::Waiting && active)
                emit historySearched(report);
        });
    }
    if (translating && capabilities.testFlag(Capability::Streaming)) {
        connect(active.get(), &Requester::preview, this, [this, id](const QString &text, const QStringList &lines) {
            if (id != generation || phase != Phase::Waiting || !active || (text == draft && lines == progress))
                return;
            draft = text;
            progress = lines;
            if (query.view == View::Translation)
                presentWaiting();
        });
    }
    connect(active.get(), &Requester::finished, this,
            [this, id, service, view = query.view, context](LookupResult result, bool retryable) {
        if (id != generation || phase != Phase::Waiting || !active)
            return;
        auto usage = active->usage();
        usage.service = service;
        usage.view = view;
        usage.failed = !result;
        if (result && !result->translation.isEmpty()) {
            usage.imageTranslated = !query.jpeg.isEmpty();
            usage.characters = query.text.toUcs4().size();
        }
        usage.dictionary = result && !result->entries.isEmpty();
        logResult(context, usage, phaseTimer.elapsed(), retryable);
        progress.clear();
        if (result || !retryable || !active->canResume()) {
            draft.clear();
            active.release()->deleteLater();
        }
        emit measured(usage);
        if (id == generation)
            accept(std::move(result), retryable);
    });
    waiting();
    if (generation == id && active)
        active->start();
}

void Session::waiting()
{
    emit status(query.view == View::Translation ? qtTrId("status.translating") : qtTrId("status.dictionary"));
    presentWaiting();
}

void Session::presentWaiting()
{
    if (query.view == View::Dictionary)
        return emit present({anchor, query.view, qtTrId("status.dictionary"), ResultState::Waiting, switchable(), {}});
    const auto content = draft.isEmpty() && progress.isEmpty() ? qtTrId("status.translating") : draft;
    const auto state = draft.isEmpty() ? ResultState::Waiting : ResultState::Preview;
    emit present({anchor, query.view, content, state, switchable(), {}, false, progress});
}

void Session::accept(LookupResult result, bool retryable)
{
    const bool combined = pendingBoth;
    pendingBoth = false;
    if (!result) {
        query.initial = retryable && combined && query.view == View::Translation;
        return show(result.error(), ResultState::Failed, retryable);
    }

    if (!result->translation.isEmpty() && cache.translation.isEmpty()) {
        cache.translation = result->translation;
        if (glossary && query.glossary.enabled)
            glossary->record(query.text, result->observations);
        emit translated(query.text, cache.translation);
    }
    if (!result->entries.isEmpty() && cache.entries.isEmpty())
        cache.entries = result->entries;

    const bool translating = query.view == View::Translation;
    if (translating && !cache.translation.isEmpty())
        return show(cache.translation);
    if (!translating && !cache.entries.isEmpty())
        return show({});

    // A partial response can require one targeted call, never another combined call.
    if (combined && (!cache.translation.isEmpty() || !cache.entries.isEmpty())) {
        Log::write(Log::Debug, "lookup.partial", {{"session", sessionId}, {"missing", viewName(query.view)}});
        ++generation;
        return lookup();
    }
    Log::write(Log::Warning, "lookup.empty", {{"session", sessionId}, {"view", viewName(query.view)}});
    show(translating ? qtTrId("error.translation") : qtTrId("error.dictionary"), ResultState::Failed);
}

void Session::show(const QString &message, ResultState state, bool retryable)
{
    const bool error = state == ResultState::Failed;
    Log::write(Log::Debug, "session.presenting", {{"session", sessionId}, {"view", viewName(query.view)},
               {"error", error}, {"retryable", retryable}});
    const bool streamed = phase == Phase::Waiting && query.view == View::Translation && !error
        && capabilities.testFlag(Capability::Streaming);
    phase = retryable ? Phase::Retryable : Phase::Showing;
    emit status(error ? qtTrId("status.error") : qtTrId("status.done"));
    Presentation data{anchor, query.view, message, state, switchable(), {}, retryable};
    data.streamed = streamed;
    if (!error && query.view == View::Dictionary)
        data.entries = cache.entries;
    emit present(data);
}
