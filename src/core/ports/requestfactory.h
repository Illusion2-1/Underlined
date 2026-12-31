#pragma once

#include "history.h"
#include "core/domain/types.h"
#include "core/domain/historyranking.h"
#include "core/domain/terminology.h"
#include "core/domain/usage.h"
#include "core/domain/lookupresult.h"
#include <QObject>
#include <atomic>
#include <memory>
#include <optional>

struct Lookup {
    View view;
    QString text;
    Settings settings;
    bool initial = true;
    Terminology glossary;
    std::optional<TermResolutionInput> resolution;
    QByteArray jpeg;
    std::shared_ptr<HistoryReader> history;

    bool wantsBoth(Capabilities capabilities) const
    {
        // A review loop produces one confirmed translation. Fetch a dictionary on demand.
        return !settings.translationPolicy.loopConfirm && jpeg.isEmpty() && !resolution && initial && view == View::Translation
            && capabilities.testFlag(Capability::CombinedLookup) && !settings.translator.isEmpty()
            && settings.translator == settings.dictionary;
    }
};

// One operation per lookup. Destroying an unfinished requester cancels it.
class Requester : public QObject
{
    Q_OBJECT
    inline static std::atomic<qint64> nextTrace{0};
public:
    const qint64 traceId = ++nextTrace; // One lookup, including all its network turns.
    virtual void start() = 0;
    // After a retryable failure, start() may continue a saved turn with fresh usage counters.
    virtual bool canResume() const { return false; }
    RequestUsage usage() const { return metrics; }

protected:
    RequestUsage metrics;

signals:
    // Replace both fields together. Progress is never part of the translation.
    void preview(QString text, QStringList progress = {});
    void historySearched(HistoryReport report);
    void finished(LookupResult result, bool retryable = false);
};

using CreatedRequest = tl::expected<std::unique_ptr<Requester>, QString>;

class RequestFactory
{
public:
    virtual ~RequestFactory() = default;
    virtual Capabilities translationCapabilities(const QString &id) const = 0;
    virtual CreatedRequest create(const Lookup &query) const = 0;
};
