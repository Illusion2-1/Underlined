#include "controller.h"
#include "presets.h"
#include "uimodels.h"
#include "core/log.h"
#include "storage/glossaryfile.h"
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QStandardPaths>

Controller::Controller(Session &session, GlossaryService &terms,
                       const ApiCatalog &catalog,
                       std::shared_ptr<CredentialStore> vault)
    : session(session), terms(terms), catalog(catalog),
      credentials(this->catalog, std::move(vault)), config(this->catalog, credentials.initialKeys()),
      tracker(this->catalog), settingsFlow(config, credentials, session, terms, tracker)
{
    for (const auto &info : catalog.services) {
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
    settingsFlow.start(models.get(), account.get());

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

QVariantMap Controller::glossaryStatus() const
{
    return {{"resolving", terms.resolving()}, {"failed", terms.failed()}, {"error", terms.error()}};
}

QVariantMap Controller::previewGlossary(const QUrl &file)
{
    pendingImport.reset();
    auto contents = GlossaryFile::read(file);
    if (!contents)
        return {{"error", contents.error()}};
    QMap<QString, int> counts;
    for (const auto &term : std::as_const(contents->terms))
        ++counts[term.language];
    QStringList languages;
    const auto targets = config.languages().options("targets");
    for (const auto &target : targets) {
        const auto option = target.toMap();
        const auto count = counts.take(option["id"].toString());
        if (count)
            languages << QStringLiteral("%1 (%2)").arg(option["label"].toString()).arg(count);
    }
    if (!counts.isEmpty())
        return {{"error", qtTrId("glossary.unsupportedLanguage").arg(counts.firstKey())}};
    // Commit exactly what was previewed, even if the file is moved or changed.
    pendingImport = std::move(contents->terms);
    return {{"name", terms.availableName(contents->name)}, {"description", contents->description},
            {"threshold", contents->threshold}, {"languages", languages.join("  ·  ")},
            {"termCount", pendingImport->size()}};
}

bool Controller::saveGlossary(int id, const QString &name, const QString &description, int threshold,
                              const QString &model, const QString &effort, bool importing)
{
    if (!importing)
        return terms.saveBook(id, name, description, threshold, model, effort);
    if (id || !pendingImport || !terms.saveBook(0, name, description, threshold, model, effort, *pendingImport))
        return false;
    pendingImport.reset();
    return true;
}

QUrl Controller::glossaryExportUrl() const
{
    auto name = terms.snapshot().active.name.left(72);
    if (!name.isEmpty() && name.back().isHighSurrogate())
        name.chop(1);
    name.replace(QRegularExpression(R"([\\/:*?"<>|\x00-\x1f])"), "_");
    QDir directory(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    if (!directory.exists())
        directory = QDir::home();
    return QUrl::fromLocalFile(directory.filePath("Underlined - " + name + ".json"));
}

QString Controller::exportGlossary(const QUrl &file) const
{
    QList<SharedTerm> rows;
    if (!terms.sharedTerms(rows))
        return qtTrId("glossary.storage");
    return GlossaryFile::write(file, terms.snapshot().active, rows);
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
