#pragma once

#include "core/domain/usage.h"
#include "offlinemodels.h"
#include "chatgptaccount.h"
#include <functional>
#include <memory>
#include <tl/expected.hpp>
#include <QStringList>
#include <QUrl>

QUrl parseBaseUrl(const QString &value);

using QuotaResult = tl::expected<Quotas, QString>;
using QuotaCallback = std::function<void(QuotaResult)>;
using QuotaReader = std::function<void(const QUrl &, const QString &, QObject *, QuotaCallback)>;

struct ApiInfo {
    QString id;
    QString label;
    QString keyEnv;
    QString keyLabel;
    QString defaultBaseUrl;
    QuotaReader fetchQuota;
    std::shared_ptr<OfflineModels> offline;
    std::shared_ptr<ChatGptAccount> chatgpt;
};

struct ApiCatalog {
    QList<ApiInfo> translations;
    QList<ApiInfo> dictionaries;
    QStringList inferenceIds;
};
