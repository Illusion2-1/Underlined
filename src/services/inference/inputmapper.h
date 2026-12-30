#pragma once

#include "input.h"
#include "core/domain/types.h"

struct Lookup;

namespace Inference {
// Snapshot registration metadata only. Never retain the lookup or its credentials.
struct InputMapper {
    QString service;
    QString defaultModel;
    Capabilities features;

    InferenceInput map(const Lookup &query, const QString &key, const QUrl &baseUrl) const;
};
}
