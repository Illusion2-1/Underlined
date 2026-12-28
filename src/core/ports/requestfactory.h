#pragma once

#include "core/domain/types.h"
#include "core/domain/usage.h"
#include "core/domain/lookupresult.h"
#include <QObject>
#include <memory>

// One operation per lookup. Destroying an unfinished requester cancels it.
class Requester : public QObject
{
    Q_OBJECT
public:
    virtual void start() = 0;
    RequestUsage usage() const { return metrics; }

protected:
    RequestUsage metrics;

signals:
    // Complete replacement text for the current translation preview only.
    void preview(QString text);
    void previewCleared();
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
