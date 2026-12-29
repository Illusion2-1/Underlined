#pragma once

#include "core/ports/capture.h"
#include "core/ports/requestfactory.h"
#include <QElapsedTimer>
#include <QObject>

class GlossaryService;

enum class ResultState { Hidden, Waiting, Preview, Complete, Failed };

struct Presentation {
    QPoint anchor;
    View view = View::Translation;
    QString content;
    ResultState state = ResultState::Hidden;
    bool switchable = false;
    QList<DictionaryEntry> entries;
    bool retryable = false;
    QStringList progress;
    bool streamed = false;
};

// Owns one selection. A new selection invalidates every outstanding callback.
class Session final : public QObject
{
    Q_OBJECT
public:
    Session(Capture &capture, const RequestFactory &factory, GlossaryService *glossary = nullptr);
    void begin(CaptureMode mode, const Settings &settings, std::shared_ptr<HistoryReader> history = {});
    void toggle();
    void retry();
    void dismiss();
signals:
    void present(Presentation data);
    void hidden();
    void status(QString message);
    void translated(QString source, QString translation);
    void historySearched(HistoryReport report);
    void measured(RequestUsage usage);
private:
    enum class Phase { Idle, Selecting, Reading, Waiting, Showing, Retryable };
    void invalidate(const char *reason);
    bool switchable() const;
    void lookup();
    void waiting();
    void presentWaiting();
    void accept(LookupResult result, bool retryable);
    void show(const QString &message, ResultState state = ResultState::Complete, bool retryable = false);

    Capture &capture;
    const RequestFactory &factory;
    GlossaryService *const glossary;
    std::unique_ptr<Requester> active;
    quint64 generation = 0;
    qint64 sessionId = 0; // Stays with the selection across retries and view changes.
    QElapsedTimer phaseTimer;
    Phase phase = Phase::Idle;
    CaptureMode captureMode = CaptureMode::Text;
    Lookup query{};
    Capabilities capabilities;
    QPoint anchor;
    LookupOutput cache;
    QString draft;
    QStringList progress;
    bool pendingBoth = false;
};
