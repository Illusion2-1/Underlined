#include "usagestore.h"
#include "storage/appsettings.h"
#include "core/log.h"
#include <limits>

namespace {
QString dayKey(QDate date)
{
    return date.toString(Qt::ISODate);
}
}

QVariantMap Usage::dailyTotals(const QVariantMap &saved)
{
    QVariantMap values;
    for (const auto *key : {"requests", "failed", "translations", "dictionaries", "characters",
                            "sent", "received", "tokens", "tokenReports"})
        values.insert(key, saved.value(key).toLongLong());
    return values;
}

void Usage::record(const RequestUsage &usage, QDate date)
{
    AppSettings store;
    store.beginGroup("usage");
    auto day = dailyTotals(store.value(dayKey(date)).toMap());
    const auto add = [&](const char *key, qint64 value) {
        const auto current = day.value(key).toLongLong();
        if (value >= 0 && current <= std::numeric_limits<qint64>::max() - value)
            day[key] = current + value;
    };
    add("requests", usage.requests);
    add("failed", usage.failed);
    add("translations", usage.characters > 0 || usage.imageTranslated);
    add("dictionaries", usage.dictionary);
    add("characters", usage.characters);
    add("sent", usage.sent);
    add("received", usage.received);
    if (usage.tokens >= 0) {
        add("tokens", usage.tokens);
        add("tokenReports", qMax(1, usage.tokenReports));
    }
    store.setValue(dayKey(date), day);
    store.sync();
    if (store.status() != QSettings::NoError)
        Log::write(Log::Error, "usage.write_failed", {{"status", int(store.status())}});
}

QVariantList Usage::history(QDate today)
{
    AppSettings store;
    store.beginGroup("usage");
    const auto first = today.addDays(1 - days);
    for (const auto &key : store.childKeys()) {
        if (QDate::fromString(key, Qt::ISODate) < first)
            store.remove(key);
    }
    QVariantList result;
    for (auto date = first; date <= today; date = date.addDays(1)) {
        auto day = dailyTotals(store.value(dayKey(date)).toMap());
        day.insert("date", date.toString("MM/dd"));
        day.insert("traffic", day["sent"].toLongLong() + day["received"].toLongLong());
        result.append(day);
    }
    return result;
}
