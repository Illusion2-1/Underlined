#include "usagetracker.h"
#include "storage/usagestore.h"
#include "core/log.h"
#include <QDateTime>

UsageTracker::UsageTracker(const ApiCatalog &catalog) : catalog(catalog)
{
    connect(&rollover, &QTimer::timeout, this, [this, today = QDate::currentDate()]() mutable {
        if (today != QDate::currentDate()) {
            today = QDate::currentDate();
            emit usageChanged();
        }
    });
    rollover.start(60000);
}

QVariantList UsageTracker::history() const
{
    return Usage::history();
}

void UsageTracker::record(const RequestUsage &usage)
{
    Usage::record(usage);
    emit usageChanged();
    const auto *service = catalog.find(usage.view, usage.service);
    if (service && !service->chatgpt && service->capabilities.testFlag(Capability::Inference))
        updateQuota(usage.service, usage.quotas);
}

void UsageTracker::invalidate(const Settings &current, const Settings &next, bool uiLanguageChanged)
{
    if (current.translator != next.translator || current.dictionary != next.dictionary ||
        current.models != next.models || current.baseUrls != next.baseUrls ||
        current.apiKeys != next.apiKeys || uiLanguageChanged) {
        quotaContext.reset();
        limits.clear();
        emit quotasChanged();
    }
}

void UsageTracker::updateQuota(const QString &id, const QuotaResult &result)
{
    Log::write(result ? Log::Debug : Log::Warning, "quota.updated",
               {{"service", id}, {"success", bool(result)}});
    QVariantList rows;
    const auto append = [&](const char *label, Quota amount) {
        if (amount.used >= 0)
            rows.append(QVariantMap{{"label", label}, {"used", amount.used}, {"limit", amount.limit}});
    };
    if (result) {
        append("quota.requests", result->requests);
        append("quota.tokens", result->tokens);
        append("quota.characters", result->characters);
        append("quota.keyCharacters", result->keyCharacters);
    }
    limits.insert(id, QVariantMap{{"rows", rows}, {"error", result ? QString() : result.error()},
                                  {"time", QDateTime::currentDateTime().toString("MM/dd HH:mm")}});
    emit quotasChanged();
}

void UsageTracker::refresh(const Settings &settings, bool keyringBusy)
{
    const auto id = settings.translator;
    if (keyringBusy || limits.value(id).toMap().value("loading").toBool()) {
        Log::write(Log::Debug, "quota.refresh_skipped", {{"reason", keyringBusy ? "keyring_busy" : "already_loading"}});
        return;
    }
    const auto *service = catalog.find(View::Translation, id);
    if (!service || !service->fetchQuota)
        return;
    const auto url = settings.baseUrls.value(id);
    const auto base = parseBaseUrl(url.isEmpty() ? service->defaultBaseUrl : url);
    if (!base.isValid())
        return updateQuota(id, tl::make_unexpected(qtTrId("error.baseUrl")));
    Log::write(Log::Debug, "quota.refresh_started", {{"service", id}});
    limits.insert(id, QVariantMap{{"loading", true}});
    emit quotasChanged();
    quotaContext = std::make_unique<QObject>();
    service->fetchQuota(base, settings.apiKeys.value(service->keyEnv), quotaContext.get(),
                        [this, id](QuotaResult result) { updateQuota(id, result); });
}
