#pragma once

#include "languages.h"
#include "core/ports/apicatalog.h"

// Runtime selection and non-secret preferences. Changes are validated on a copy.
class UserSettings final : public QObject
{
    Q_OBJECT
public:
    UserSettings(const ApiCatalog &catalog, const QHash<QString, QString> &keys);

    Settings current;
    Languages languages;
    QString logLevel() const { return preferredLogLevel; }
    bool setLogLevel(const QString &level);
    bool usesApiKey(const Settings &values) const;
    tl::expected<Settings, QString> edited(const QVariantMap &values, const OfflineModels *models) const;
    QString save();

signals:
    void changed();

private:
    QJsonObject logFields() const;

    const ApiCatalog &catalog;
    QString preferredLogLevel;
};
