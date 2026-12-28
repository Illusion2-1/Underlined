#pragma once

#include "credentials.h"
#include "settings.h"

class Session;
class GlossaryService;
class UsageTracker;

// One save can span a vault read and write. Only a validated candidate with
// successful credential changes can replace the settings used by the session.
class SettingsFlow final : public QObject
{
    Q_OBJECT
public:
    SettingsFlow(UserSettings &config, Credentials &credentials, Session &session,
                 GlossaryService &terms, UsageTracker &tracker);
    void start(OfflineModels *models, ChatGptAccount *account);
    void prepareOnline();
    void apply(const SettingsPatch &patch, const Credentials::Changes &keys);

signals:
    void keysReady();
    void saveFinished(QString error);

private:
    void commit(const Settings &next, const QString &uiLanguage);

    UserSettings &config;
    Credentials &credentials;
    Session &session;
    GlossaryService &terms;
    UsageTracker &tracker;
    OfflineModels *models = nullptr;
    ChatGptAccount *account = nullptr;
};
