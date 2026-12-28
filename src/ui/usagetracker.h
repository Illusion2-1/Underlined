#pragma once

#include "core/ports/apicatalog.h"
#include <QTimer>

// History is persisted, while quota snapshots and their requests belong to this UI session.
class UsageTracker final : public QObject
{
    Q_OBJECT
public:
    explicit UsageTracker(const ApiCatalog &catalog);
    QVariantList history() const;
    QVariantMap quotas() const { return limits; }
    void record(const RequestUsage &usage);
    void refresh(const Settings &settings, bool keyringBusy);
    void invalidate(const Settings &current, const Settings &next, bool uiLanguageChanged);

signals:
    void usageChanged();
    void quotasChanged();

private:
    void updateQuota(const QString &id, const QuotaResult &result);

    const ApiCatalog &catalog;
    QTimer rollover;
    QVariantMap limits;
    std::unique_ptr<QObject> quotaContext;
};
