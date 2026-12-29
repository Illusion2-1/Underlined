#pragma once

#include "core/domain/types.h"
#include "core/domain/historyranking.h"
#include "core/domain/usage.h"
#include "core/domain/lookupresult.h"
#include <QObject>
#include <atomic>
#include <memory>

// One operation per lookup. Destroying an unfinished requester cancels it.
class Requester : public QObject
{
    Q_OBJECT
    inline static std::atomic<qint64> nextTrace{0};
public:
    const qint64 traceId = ++nextTrace; // One lookup, including all its network turns.
    virtual void start() = 0;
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
