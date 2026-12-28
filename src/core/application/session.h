#pragma once

#include "core/ports/capture.h"
#include "core/ports/requestfactory.h"
#include <QElapsedTimer>
#include <QObject>

class GlossaryService;

struct Presentation {
    QPoint anchor;
    View view;
    QString content;
    bool error;
    bool switchable;
    QList<DictionaryEntry> entries;
    bool retryable = false;
    bool preview = false;
    QStringList progress;
    bool streamed = false;
};

// Owns one selection. A new selection invalidates every outstanding callback.
class Session final : public QObject
{
    Q_OBJECT
public:
    Session(Capture &capture, const RequestFactory &factory, GlossaryService *glossary = nullptr);
    void begin(CaptureMode mode, const Settings &settings);
    void toggle();
    void retry();
    void dismiss();
signals:
    void present(Presentation data);
    void hidden();
    void status(QString message);
    void translated();
    void measured(RequestUsage usage);
private:
    enum class Phase { Idle, Selecting, Reading, Waiting, Showing, Retryable };
    void invalidate(const char *reason);
    bool switchable() const;
    void lookup();
    void waiting();
    void presentWaiting();
    void accept(LookupResult result, bool retryable);
    void show(const QString &message, bool error = false, bool retryable = false);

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
