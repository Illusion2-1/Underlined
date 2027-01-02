#pragma once

#include "core/domain/usage.h"
#include "core/domain/types.h"
#include "offlinemodels.h"
#include "inferencemodels.h"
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
    Capabilities capabilities;
    QString defaultModel;
    std::shared_ptr<InferenceModels> models;

    bool usesModel() const { return !keyEnv.isEmpty() && capabilities.testFlag(Capability::Inference); }

    bool supports(View view) const
    {
        return capabilities.testFlag(view == View::Translation ? Capability::Translation : Capability::Dictionary);
    }
};

struct ApiCatalog {
    QList<ApiInfo> services;

    int count(View view) const;

    const ApiInfo *find(View view, const QString &id) const;
    Capabilities capabilities(View view, const QString &id) const;
    bool offline(const Settings &settings) const;
    bool usesChatGpt(const Settings &settings) const;
};
