#pragma once

#include <QVariantMap>

struct ModelInfo {
    QString id;
    QString label;
    // Zero denotes an omitted limit. Context is shared by input and output.
    int input = 0;
    int output = 0;
    int context = 0;

    QVariantMap fields() const
    {
        return {{"id", id}, {"label", label}, {"input", input}, {"output", output}, {"context", context}};
    }
};
