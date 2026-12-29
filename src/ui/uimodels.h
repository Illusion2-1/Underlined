#pragma once

#include "core/domain/lookupresult.h"
#include <QVariantMap>

struct ApiCatalog;
class Credentials;
class GlossaryService;
struct HistoryReport;
class Languages;
class OfflineModels;
struct Settings;

// Read-only projections for QML. Credentials are represented by status flags only.
namespace UiModels {
QVariantMap historyReport(const HistoryReport &report);
QString offlineLanguage(const QString &code);
QVariantList dictionary(const QList<DictionaryEntry> &entries);
QVariantMap glossary(const GlossaryService &terms, const QString &translator);
QVariantMap preferences(const Settings &settings, const ApiCatalog &catalog, const Languages &languages,
                        const Credentials &keys, const OfflineModels *models);
QVariantMap offline(const OfflineModels *models);
}
