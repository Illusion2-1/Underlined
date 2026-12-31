#pragma once

#include "languages.h"
#include "settingspatch.h"
#include "core/ports/apicatalog.h"

// Runtime selection and non-secret preferences. Changes are validated on a copy.
class UserSettings final : public QObject
{
    Q_OBJECT
public:
    UserSettings(const ApiCatalog &catalog, const QHash<QString, QString> &keys);

    const Settings &current() const { return active; }
    const Languages &languages() const { return languageCatalog; }
    QString logLevel() const { return preferredLogLevel; }
    bool setLogLevel(const QString &level);
    QString setPreprocessingScript(const QString &script);
    bool setHistory(int limit, const QString &eviction, bool allowModel);
    bool usesApiKey(const Settings &values) const;
    tl::expected<Settings, QString> edited(const SettingsPatch &patch, const OfflineModels *models) const;
    bool setupNeeded() const;
    bool skipSetup() const;

signals:
    void changed();

private:
    friend class SettingsFlow;
    void replaceKeys(const QHash<QString, QString> &keys) { active.apiKeys = keys; }
    void activate(const Settings &next) { active = next; }
    QString save();
    QJsonObject logFields() const;

    const ApiCatalog &catalog;
    Languages languageCatalog;
    Settings active;
    QString preferredLogLevel;
};
