#pragma once

#include "core/domain/lookupresult.h"
#include "tools/tool.h"
#include <QJsonObject>
#include <variant>

namespace Inference {
// Only a tool reply adds a call and its output to the provider's history.
// Reasons are static diagnostic codes, never model-generated text.
struct ToolReply {
    QJsonObject output;
    const char *reason = nullptr;
};
struct Correction {
    const char *reason;
};
struct Failure {
    const char *messageId;
    const char *reason;
    bool retryable = false;
};
using Outcome = std::variant<ToolReply, HistorySearch, Correction, LookupOutput, Failure>;
}
