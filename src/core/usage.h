#pragma once

#include <QDate>
#include <QVariantList>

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
};

namespace Usage {
constexpr int days = 30;
QVariantMap dailyTotals(const QVariantMap &saved);
void record(const RequestUsage &usage, QDate date = QDate::currentDate());
QVariantList history(QDate today = QDate::currentDate());
}
