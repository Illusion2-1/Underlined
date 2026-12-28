#pragma once

#include "types.h"

// Negative values mean that the provider did not report this field.
struct Quota {
    qint64 used = -1;
    qint64 limit = -1;
};

struct Quotas {
    Quota requests;
    Quota tokens;
    Quota characters;
    Quota keyCharacters;
};

// One completed lookup. A glossary-assisted lookup may span several provider calls.
struct RequestUsage {
    QString service;
    View view = View::Translation; // Requested view, even when the result is partial or failed.
    qint64 sent = 0;
    qint64 received = 0;
    qint64 tokens = -1;
    int requests = 1;
    int tokenReports = 0;
    int characters = 0;
    bool dictionary = false;
    bool failed = false;
    Quotas quotas;
    // Transient diagnostics only. Zero indicates no HTTP response.
    int httpStatus = -1;
    int networkError = 0;
    const char *failureReason = nullptr; // Static diagnostic code, never a provider message.
    bool imageTranslated = false; // No source character count without OCR.
};
