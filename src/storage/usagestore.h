#pragma once

#include "core/domain/usage.h"
#include <QDate>
#include <QVariantList>

namespace Usage {
constexpr int days = 30;
QVariantMap dailyTotals(const QVariantMap &saved);
void record(const RequestUsage &usage, QDate date = QDate::currentDate());
QVariantList history(QDate today = QDate::currentDate());
}
