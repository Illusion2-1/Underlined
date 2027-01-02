#include "controller.h"
#include "presets.h"
#include "uimodels.h"
#include "core/domain/textpreprocessor.h"
#include "core/log.h"
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>

Controller::Controller(Session &session, GlossaryService &terms,
                       const ApiCatalog &catalog,
                       std::shared_ptr<CredentialStore> vault)
    : session(session), terms(terms), catalog(catalog),
      credentials(this->catalog, std::move(vault)), config(this->catalog, credentials.initialKeys()),
      history(session, config, this->catalog), books(terms, config.languages()),
      tracker(this->catalog), settingsFlow(config, credentials, session, terms, tracker)
{
    connect(&history, &HistoryFlow::changed, this, &Controller::historyChanged);
    connect(&history, &HistoryFlow::callChanged, this, &Controller::historyCallChanged);
    connect(&history, &HistoryFlow::previewReady, this, &Controller::historyPreviewReady);
    for (const auto &info : catalog.services) {
        if (info.models)
            connect(info.models.get(), &InferenceModels::changed, this, &Controller::modelCatalogsChanged);
        if (info.chatgpt) {
            account = info.chatgpt;
            connect(account.get(), &ChatGptAccount::changed, this, &Controller::chatGptChanged);
            connect(account.get(), &ChatGptAccount::welcome, this, &Controller::chatGptWelcome);
            connect(account.get(), &ChatGptAccount::accountChanged, this, [this] {
                if (this->catalog.usesChatGpt(config.current())) {
                    this->session.dismiss();
                    this->terms.configure(config.current());
                }
            });
        }
        if (info.offline) {
            models = info.offline;
            connect(models.get(), &OfflineModels::changed, this, &Controller::offlineChanged);
        }
    }
    connect(&config, &UserSettings::changed, this, &Controller::settingsChanged);
    connect(&credentials, &Credentials::busyChanged, this, &Controller::keyringBusyChanged);
    connect(&settingsFlow, &SettingsFlow::keysReady, this, &Controller::settingsChanged);
    connect(&settingsFlow, &SettingsFlow::saveFinished, this, &Controller::saveFinished);
    connect(&terms, &GlossaryService::snapshotChanged, this, &Controller::glossaryChanged);
    connect(&terms, &GlossaryService::statusChanged, this, &Controller::glossaryStatusChanged);
    connect(this, &Controller::settingsChanged, this, &Controller::loadModels);
    settingsFlow.start(models.get(), account.get());
    loadModels();

    connect(&session, &Session::hidden, this, [this] {
        const bool visible = currentResult.active();
        currentResult = {};
        emit hidden();
        if (visible)
            emit resultChanged();
    });
    connect(&tracker, &UsageTracker::usageChanged, this, &Controller::usageChanged);
    connect(&tracker, &UsageTracker::quotasChanged, this, &Controller::quotasChanged);
    connect(&session, &Session::measured, &tracker, &UsageTracker::record);
    connect(&session, &Session::translated, this, [this] {
        ++completed;
        emit countChanged();
    });
    connect(&session, &Session::status, this, [this](const QString &status) {
        message = status;
        emit statusChanged();
    });
    connect(&session, &Session::present, this, [this](const Presentation &data) {
        currentResult = ResultModel(data);
        emit resultChanged();
    });
}

void Controller::begin(CaptureMode mode)
{
    session.begin(mode, config.current(), history.reader());
}

QVariantList Controller::usage() const
{
    return tracker.history();
}

void Controller::refreshQuota()
{
    tracker.refresh(config.current(), keyringBusy());
}

QVariantMap Controller::glossary() const
{
    return UiModels::glossary(terms, config.current().translator);
}

bool Controller::saveTerm(int id, const QString &source, const QString &translation, const QVariantMap &usage)
{
    if (usage.isEmpty())
        return terms.saveTerm(id, source, translation);
    const auto parsed = TermUsage::parse(QJsonObject::fromVariantMap(usage));
    return parsed && terms.saveTerm(id, source, translation, *parsed);
}

QVariantMap Controller::glossaryStatus() const
{
    return {{"resolving", terms.resolving()}, {"failed", terms.failed()}, {"error", terms.error()}};
}

QVariantMap Controller::preferences() const
{
    return UiModels::preferences(config.current(), catalog, config.languages(), credentials, models.get());
}

void Controller::startSetup()
{
    if (!config.setupNeeded())
        return;
    const auto modes = Presets::bundled(catalog, config.languages());
    if (!modes.isEmpty())
        emit setupRequested(modes);
}

bool Controller::skipSetup()
{
    return config.skipSetup();
}

void Controller::importLink(const QString &link)
{
    emit importRequested(Presets::fromLink(link, catalog, config.languages()));
}

QVariantMap Controller::modelCatalogs() const
{
    QVariantMap catalogs;
    for (const auto &service : catalog.services)
        if (service.models)
            catalogs.insert(service.id, service.models->state());
    return catalogs;
}

void Controller::loadModels()
{
    if (keyringBusy())
        return;
    const auto &settings = config.current();
    for (const auto &service : catalog.services) {
        if (!service.models)
            continue;
        const bool active = !catalog.offline(settings)
            && (settings.translator == service.id || settings.dictionary == service.id);
        const auto url = settings.baseUrls.value(service.id);
        service.models->load(parseBaseUrl(url.isEmpty() ? service.defaultBaseUrl : url),
                             active ? settings.apiKeys.value(service.keyEnv) : QString{}, false);
    }
}

void Controller::refreshModels(const QString &id, const QString &url, const QString &key)
{
    if (keyringBusy())
        return;
    for (const auto &service : catalog.services) {
        if (service.id != id || !service.models)
            continue;
        const auto endpoint = parseBaseUrl(url);
        if (!endpoint.isValid())
            return;
        const auto saved = config.current().baseUrls.value(id);
        const auto savedUrl = parseBaseUrl(saved.isEmpty() ? service.defaultBaseUrl : saved);
        // Only a committed destination may reuse a saved credential.
        const auto secret = key.isEmpty() && endpoint == savedUrl ? config.current().apiKeys.value(service.keyEnv) : key;
        service.models->load(endpoint, secret, true);
    }
}

QVariantMap Controller::offline() const
{
    return UiModels::offline(models.get());
}

QStringList Controller::logLevels() const
{
    return Log::levels();
}

QString Controller::logLevelOverride() const
{
    return Log::levelOverride();
}

bool Controller::setLogLevel(const QString &level)
{
    if (!config.setLogLevel(level))
        return false;
    emit logLevelChanged();
    return true;
}

QString Controller::setPreprocessingScript(const QString &script)
{
    if (keyringBusy())
        return qtTrId("settings.busy");
    const auto error = config.setPreprocessingScript(script);
    if (error.isEmpty())
        emit preprocessingScriptChanged();
    return error;
}

QVariantMap Controller::previewPreprocessing(const QString &script, const QString &sample) const
{
    const auto program = TextPreprocessor::parse(script);
    if (!program)
        return {{"error", program.error()}};
    if (sample.isEmpty())
        return {};
    const auto output = program->apply(sample);
    if (!output)
        return {{"warning", output.error().message}};
    return {{"text", *output}};
}

void Controller::prepareOnline()
{
    settingsFlow.prepareOnline();
}

void Controller::apply(const QVariantMap &values)
{
    settingsFlow.apply(SettingsPatch::fromForm(values), Credentials::Changes::fromForm(values));
}

void Controller::signInChatGpt(int index, bool consent)
{
    if (account)
        account->signIn(index, consent, QDesktopServices::openUrl);
}

void Controller::manageChatGptUsage()
{
    QDesktopServices::openUrl(QUrl("https://chatgpt.com/settings/usage"));
}

void Controller::removeModel(const QString &id)
{
    if (!models)
        return;
    if (catalog.offline(config.current()) && config.current().offlineModel == id)
        session.dismiss();
    models->remove(id);
}

void Controller::copy(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}
