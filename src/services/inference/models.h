#pragma once

#include "core/ports/inferencemodels.h"
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSet>

namespace Inference {
ModelInfo modelInfo(const QJsonValue &item, const QString &id, const QString &label);

class Models final : public InferenceModels
{
public:
    enum Provider { OpenAI, Gemini };
    Models(QNetworkAccessManager &network, Provider provider) : network(network), provider(provider) {}
    ~Models() override;
    void load(const QUrl &baseUrl, const QString &key, bool refresh) override;
    QVariantMap state() const override;
    ModelInfo find(const QUrl &baseUrl, const QString &key, const QString &id) const override;

private:
    void cancel();
    void fetch(QNetworkRequest request);

    QNetworkAccessManager &network;
    const Provider provider;
    QPointer<QNetworkReply> pending;
    QUrl endpoint;
    QByteArray credential;
    QList<ModelInfo> models, pages;
    QSet<QString> seen, cursors;
    bool failed = false;
};
}
