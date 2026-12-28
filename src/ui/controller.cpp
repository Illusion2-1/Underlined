#include "controller.h"
#include "presets.h"
#include "uimodels.h"
#include "core/log.h"
#include "storage/appsettings.h"
#include "storage/glossaryfile.h"
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QStandardPaths>

Controller::Controller(Session &session, GlossaryService &terms,
#ifndef Q_OS_ANDROID
                       ScreenCapture &capture, Shortcuts &keys,
#endif
                       const ApiCatalog &catalog,
                       std::shared_ptr<CredentialStore> vault)
    : session(session), terms(terms),
#ifndef Q_OS_ANDROID
      capture(capture), hotkeys(keys),
#endif
      catalog(catalog),
      credentials(this->catalog, std::move(vault)), config(this->catalog, credentials.initialKeys()),
      tracker(this->catalog)
{
    for (const auto &info : catalog.services) {
        if (info.chatgpt) {
            account = info.chatgpt;
            connect(account.get(), &ChatGptAccount::changed, this, &Controller::chatGptChanged);
            connect(account.get(), &ChatGptAccount::welcome, this, &Controller::chatGptWelcome);
            connect(account.get(), &ChatGptAccount::accountChanged, this, [this] {
                if (this->catalog.usesChatGpt(config.current)) {
                    this->session.dismiss();
                    this->terms.configure(config.current);
                }
            });
        }
        if (info.offline) {
            models = info.offline;
            connect(models.get(), &OfflineModels::changed, this, &Controller::offlineChanged);
        }
    }
    connect(&config, &UserSettings::changed, this, &Controller::settingsChanged);
    connect(&config, &UserSettings::changed, this, &Controller::shortcutsChanged);
    connect(&credentials, &Credentials::busyChanged, this, &Controller::keyringBusyChanged);
    connect(&credentials, &Credentials::keysLoaded, this, [this] {
        config.current.apiKeys = credentials.initialKeys();
        this->terms.configure(config.current);
    });
    connect(&terms, &GlossaryService::snapshotChanged, this, &Controller::glossaryChanged);
    connect(&terms, &GlossaryService::statusChanged, this, &Controller::glossaryStatusChanged);
    terms.configure(config.current);
    if (catalog.usesChatGpt(config.current))
        prepareChatGpt();
    if (config.usesApiKey(config.current))
        prepareOnline();

#ifndef Q_OS_ANDROID
    connect(&keys, &Shortcuts::activated, this, [this](CaptureMode mode) {
        Log::write(Log::Debug, "shortcuts.activated", {{"mode", mode == CaptureMode::Ocr ? "ocr" : "text"}});
        begin(mode == CaptureMode::Ocr);
    });
    connect(&keys, &Shortcuts::bindings, this, [this](QString text, QString ocr, QString state) {
        Log::write(state == "shortcuts.enabled" ? Log::Info : Log::Warning, "shortcuts.bindings",
                   {{"status", state}, {"text", !text.isEmpty()}, {"ocr", !ocr.isEmpty()}});
        labels = {text, ocr, state};
        emit shortcutsChanged();
    });
    connect(&keys, &Shortcuts::configurationFailed, this, &Controller::shortcutConfigurationFailed);
    connect(this, &Controller::shortcutConfigurationFailed, this, [] {
        Log::write(Log::Warning, "shortcuts.configuration_failed");
    });
    connect(&capture, &ScreenCapture::nativeHint, this, &Controller::nativeHint);
    connect(&capture, &ScreenCapture::selectionEnded, this, &Controller::selectionEnded);
    connect(&capture, &ScreenCapture::selecting, this, &Controller::selecting);
#endif
    connect(&session, &Session::hidden, this, &Controller::hidden);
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
        anchor = data.anchor;
        emit result(data.content, data.view == View::Dictionary, data.error, data.switchable,
                    UiModels::dictionary(data.entries), data.retryable, data.preview, data.progress, data.streamed);
    });
}

QVariantList Controller::usage() const
{
    return tracker.history();
}

void Controller::refreshQuota()
{
    tracker.refresh(config.current, keyringBusy());
}

QVariantMap Controller::glossary() const
{
    return UiModels::glossary(terms, config.current.translator);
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
    const auto targets = config.languages.options("targets");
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
    return UiModels::preferences(config.current, catalog, config.languages, credentials, models.get());
}

void Controller::startSetup()
{
    AppSettings store;
    // A successful settings save already records translationId, including after a link import.
    if (store.contains("translationId") || store.contains("translator") || store.value("setupSkipped").toBool())
        return;
    const auto modes = Presets::bundled(catalog, config.languages);
    if (!modes.isEmpty())
        emit setupRequested(modes);
}

bool Controller::skipSetup()
{
    AppSettings store;
    store.setValue("setupSkipped", true);
    store.sync();
    return store.status() == QSettings::NoError;
}

void Controller::importLink(const QString &link)
{
    emit importRequested(Presets::fromLink(link, catalog, config.languages));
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
    loadKeys();
}

void Controller::loadKeys(const QVariantMap &pending)
{
    credentials.load([this, pending] {
        emit settingsChanged();
        if (!pending.isEmpty())
            apply(pending);
    });
}

void Controller::apply(const QVariantMap &values)
{
    if (keyringBusy())
        return;
    const auto next = config.edited(values, models.get());
    if (!next)
        return emit saveFinished(next.error());
    const auto uiLanguage = values.value("uiLanguage", config.languages.uiLanguage()).toString();
    if (!config.usesApiKey(*next))
        return commit(*next, uiLanguage);
    // A programmatic switch can bypass the settings page's prepareOnline().
    if (credentials.needsLoad())
        return loadKeys(values);
    credentials.update(next->apiKeys, values, [this, candidate = *next, uiLanguage](Credentials::Result result) mutable {
        if (!result)
            return emit saveFinished(result.error());
        candidate.apiKeys = std::move(*result);
        commit(candidate, uiLanguage);
    });
}

void Controller::commit(const Settings &next, const QString &uiLanguage)
{
    session.dismiss();
    const auto &current = config.current;
    if (models && catalog.offline(current) && (!catalog.offline(next) || next.offlineModel != current.offlineModel))
        models->unload();
    tracker.invalidate(current, next, config.languages.uiLanguage() != uiLanguage);
    config.current = next;
    if (catalog.usesChatGpt(config.current))
        prepareChatGpt();
    config.languages.select(uiLanguage);
    terms.configure(config.current);
    emit saveFinished(config.save());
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
    if (catalog.offline(config.current) && config.current.offlineModel == id)
        session.dismiss();
    models->remove(id);
}

void Controller::copy(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}

#ifndef Q_OS_ANDROID
QStringList Controller::shortcuts() const
{
    const auto unbound = qtTrId("shortcuts.unbound");
    return {labels[0].isEmpty() ? unbound : labels[0], labels[1].isEmpty() ? unbound : labels[1],
            qtTrId(qPrintable(labels[2]))};
}

bool Controller::hasOcr() const
{
    return !QStandardPaths::findExecutable("tesseract").isEmpty();
}

void Controller::begin(bool ocr)
{
    if (keyringBusy()) {
        Log::write(Log::Debug, "capture.keyring_busy");
        return;
    }
    if (!ocr && capture.awaitingSelection()) {
        Log::write(Log::Debug, "capture.cancel_requested", {{"reason", "repeated_activation"}});
        return session.dismiss();
    }
    session.begin(ocr ? CaptureMode::Ocr : CaptureMode::Text, config.current);
}

void Controller::configureShortcuts()
{
    if (!hotkeys.configure())
        emit shortcutConfigurationFailed();
}

void Controller::showHint(QWindow *window)
{
    const auto area = capture.screen()->availableGeometry();
    window->setScreen(capture.screen());
    window->setPosition(area.center().x() - window->width() / 2, area.top() + 36);
    window->show();
}

void Controller::showOverlay(QWindow *window)
{
    window->setScreen(capture.screen());
    window->setGeometry(capture.screen()->geometry());
    window->showFullScreen();
    window->requestActivate();
}

QPoint Controller::place(QWindow *window, QSize size, bool moved, QPoint delta)
{
    const bool wayland = QGuiApplication::platformName().startsWith("wayland");
    const bool opening = !window->isVisible();
    auto *screen = moved ? window->screen() : QGuiApplication::screenAt(anchor);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const auto area = screen->availableGeometry();
    QPoint pos;
    if (moved) {
        pos = wayland ? screen->geometry().topLeft() + window->mask().boundingRect().topLeft()
                      : window->position();
        pos += delta;
    } else {
        const auto offset = [](int x, int end, int extent) {
            return x + 14 + extent <= end ? x + 14 : x - extent - 14;
        };
        pos = {offset(anchor.x(), area.right() + 1, size.width()),
               offset(anchor.y(), area.bottom() + 1, size.height())};
    }
    pos.setX(qMax(area.left(), qMin(pos.x(), area.right() + 1 - size.width())));
    pos.setY(qMax(area.top(), qMin(pos.y(), area.bottom() + 1 - size.height())));

    if (opening)
        window->setScreen(screen);
    // Wayland does not allow absolute positioning of top-level windows.
    if (wayland) {
        pos -= screen->geometry().topLeft();
        window->setMask(QRegion(QRect(pos, size)));
        if (opening)
            window->showFullScreen();
    } else {
        window->setGeometry(QRect(pos, size));
        if (opening) {
            window->show();
            if (QGuiApplication::platformName() != "offscreen")
                window->raise();
        }
    }
    if (opening && config.current.closeOnClickOutside)
        window->requestActivate();
    return wayland ? pos : QPoint{};
}
#endif
