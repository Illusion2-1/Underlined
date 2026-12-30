#pragma once

#include "credential.h"
#include "core/ports/apicatalog.h"

struct VectorApi {
    QUrl baseUrl;
    QString apiKey;
    QString embeddingModel;
    QString rerankModel;

    static VectorApi fromSettings(const Settings &settings)
    {
        const auto &config = settings.vector;
        return {parseBaseUrl(config.baseUrl), settings.apiKeys.value(VectorConfig::keyEnv),
                config.embeddingModel, config.rerankModel};
    }

    bool ready() const
    {
        return baseUrl.isValid() && usableCredential(apiKey)
            && !embeddingModel.trimmed().isEmpty() && !rerankModel.trimmed().isEmpty();
    }
};
