#pragma once

#include <QString>

inline bool usableCredential(const QString &value)
{
    // Check the original value: trimming first would hide a trailing line break.
    return !value.trimmed().isEmpty() && !value.contains('\r') && !value.contains('\n');
}
