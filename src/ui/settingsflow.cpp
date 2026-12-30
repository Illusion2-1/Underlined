#include "settingsflow.h"
#include "usagetracker.h"
#include "core/application/glossaryservice.h"
#include "core/application/session.h"

SettingsFlow::SettingsFlow(UserSettings &config, Credentials &credentials, Session &session,
                           GlossaryService &terms, UsageTracker &tracker)
    : config(config), credentials(credentials), session(session), terms(terms), tracker(tracker)
{
    connect(&credentials, &Credentials::keysLoaded, this, [this] {
        this->config.replaceKeys(this->credentials.initialKeys());
        this->terms.configure(this->config.current());
    });
}

void SettingsFlow::start(OfflineModels *models, ChatGptAccount *account)
{
    this->models = models;
    this->account = account;
    terms.configure(config.current());
    if (account && config.catalog.usesChatGpt(config.current()))
        account->prepare();
    if (config.usesApiKey(config.current()))
        prepareOnline();
}

void SettingsFlow::prepareOnline()
{
    credentials.load([this] { emit keysReady(); });
}

void SettingsFlow::apply(const SettingsPatch &patch, const Credentials::Changes &keys)
{
    if (credentials.busy())
        return;
    const auto next = config.edited(patch, models);
    if (!next)
        return emit saveFinished(next.error());
    const auto uiLanguage = patch.uiLanguage.value_or(config.languages().uiLanguage());
    if (!config.usesApiKey(*next) && !keys.supplied.contains(VectorConfig::keyEnv)
        && !keys.removed.contains(VectorConfig::keyEnv))
        return commit(*next, uiLanguage);

    // A shortcut can bypass prepareOnline(). Revalidate against the loaded
    // keys instead of restoring the candidate from before the read.
    if (credentials.needsLoad()) {
        return credentials.load([this, patch, keys] {
            emit keysReady();
            apply(patch, keys);
        });
    }
    credentials.update(next->apiKeys, keys, [this, candidate = *next, uiLanguage](Credentials::Result result) mutable {
        if (!result)
            return emit saveFinished(result.error());
        candidate.apiKeys = std::move(*result);
        commit(candidate, uiLanguage);
    });
}

void SettingsFlow::commit(const Settings &next, const QString &uiLanguage)
{
    session.dismiss();
    const auto &current = config.current();
    const auto &catalog = config.catalog;
    if (models && catalog.offline(current) && (!catalog.offline(next) || next.offlineModel != current.offlineModel))
        models->unload();
    tracker.invalidate(current, next, config.languages().uiLanguage() != uiLanguage);
    config.activate(next);
    if (account && catalog.usesChatGpt(config.current()))
        account->prepare();
    config.languageCatalog.select(uiLanguage);
    terms.configure(config.current());
    emit saveFinished(config.save());
}
