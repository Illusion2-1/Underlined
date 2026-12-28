#pragma once

#include "capture.h"
#include "requestfactory.h"
#include "glossary.h"
#include <QElapsedTimer>
#include <QObject>

struct Presentation {
    QPoint anchor;
    View view;
    QString content;
    bool error;
    bool switchable;
    QList<DictionaryEntry> entries;
    bool retryable = false;
    bool preview = false;
};

// Owns one selection. A new selection invalidates every outstanding callback.
class Session final : public QObject
{
    Q_OBJECT
public:
    Session(Capture &capture, const RequestFactory &factory);
    Glossary glossary;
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
    void lookup();
    void waiting();
    void accept(LookupResult result, bool retryable);
    void show(const QString &message, bool error = false, bool retryable = false);

    Capture &capture;
    const RequestFactory &factory;
    std::unique_ptr<Requester> active;
    quint64 generation = 0;
    qint64 sessionId = 0; // Stays with the selection across retries and view changes.
    QElapsedTimer phaseTimer;
    Phase phase = Phase::Idle;
    Lookup query{};
    QPoint anchor;
    LookupOutput cache;
    QString draft;
    bool pendingBoth = false;
};
