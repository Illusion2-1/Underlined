#include "controller.h"
#include "storage/appsettings.h"
#include "storage/usagestore.h"
#include "core/log.h"
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QDesktopServices>
#include <QTimer>
#include <QGuiApplication>
#include <QSet>
#include <QStandardPaths>

namespace {
QVariantList dictionaryModel(const QList<DictionaryEntry> &entries)
{
    QVariantList words;
    for (const auto &entry : entries) {
        QVariantList senses;
        for (const auto &sense : entry.senses) {
            senses.append(QVariantMap{{"partOfSpeech", sense.partOfSpeech},
                                     {"definition", sense.definition},
                                     {"example", sense.example},
                                     {"exampleTranslation", sense.exampleTranslation}});
        }
        words.append(QVariantMap{{"term", entry.term}, {"pronunciation", entry.pronunciation},
                                 {"senses", senses}, {"collocations", entry.collocations}});
    }
    return words;
}
}

Controller::Controller(Session &session, GlossaryService &terms, ScreenCapture &capture, Shortcuts &keys,
                       const ApiCatalog &catalog,
                       std::shared_ptr<CredentialStore> vault)
    : vault(std::move(vault)), session(session), terms(terms), capture(capture), hotkeys(keys), catalog(catalog)
{
    AppSettings store;
    preferredLogLevel = store.logLevel();
    languages.select(store.value("uiLanguage").toString());
    for (const auto &info : catalog.services) {
        if (info.chatgpt) {
            account = info.chatgpt;
            connect(account.get(), &ChatGptAccount::changed, this, &Controller::chatGptChanged);
            connect(account.get(), &ChatGptAccount::welcome, this, &Controller::chatGptWelcome);
            connect(account.get(), &ChatGptAccount::accountChanged, this, [this] {
                if (this->catalog.usesChatGpt(settings)) {
                    this->session.dismiss();
                    configureGlossary();
                }
            });
        }
        if (info.offline) {
            models = info.offline;
            connect(models.get(), &OfflineModels::changed, this, &Controller::offlineChanged);
        }
        if (!info.defaultBaseUrl.isEmpty())
            settings.baseUrls.insert(info.id, store.value("baseUrls/" + info.id).toString());
        if (!info.keyEnv.isEmpty())
            settings.apiKeys.insert(info.keyEnv, qEnvironmentVariable(qPrintable(info.keyEnv)));
    }

    environment = settings.apiKeys;

    // Older installations used a combo-box index and a dictionary checkbox.
    const QStringList legacy{"openai-responses", "deepl-free", "deepl-pro"};
    const bool onlyDeepL = settings.apiKeys.value("OPENAI_API_KEY").isEmpty()
                        && !settings.apiKeys.value("DEEPL_AUTH_KEY").isEmpty();
    const auto previous = store.value("translator", onlyDeepL ? 1 : 0).toInt();
    settings.translator = store.value("translationId", legacy.value(previous, legacy.first())).toString();
    const auto oldDictionary = store.value("english", false).toBool() ? "free-dictionary" : "openai-responses";
    settings.dictionary = store.value("dictionaryId", oldDictionary).toString();
    settings.model = store.value("model", settings.model).toString();
    for (const auto &service : catalog.services) {
        if (!service.capabilities.testFlag(Capability::ReasoningEffort))
            continue;
        const auto &id = service.id;
        const auto effort = store.value("reasoningEffort/" + id).toString();
        if (Settings::effortLevels.contains(effort))
            settings.reasoningEfforts.insert(id, effort);
    }
    settings.offlineModel = store.value("offlineModel", settings.offlineModel).toString();
    settings.closeOnClickOutside = store.value("closeOnClickOutside", settings.closeOnClickOutside).toBool();
    settings.language = languages.supportedId("targets", store.value("language").toString());
    settings.ocrLanguages = languages.supportedId("ocr", store.value("ocr").toString());
    connect(&terms, &GlossaryService::changed, this, &Controller::glossaryChanged);
    configureGlossary();
    Log::write(Log::Info, "settings.loaded", settingsLogFields());
    if (this->catalog.usesChatGpt(settings))
        prepareChatGpt();
    if (usesApiKey(settings))
        prepareOnline();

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
    connect(&session, &Session::hidden, this, &Controller::hidden);
    auto *rollover = new QTimer(this);
    connect(rollover, &QTimer::timeout, this, [this, today = QDate::currentDate()]() mutable {
        if (today != QDate::currentDate()) {
            today = QDate::currentDate();
            emit usageChanged();
        }
    });
    rollover->start(60000);
    connect(&session, &Session::measured, this, [this](const RequestUsage &usage) {
        Usage::record(usage);
        emit usageChanged();
        const auto *service = this->catalog.find(usage.view, usage.service);
        if (service && !service->chatgpt && service->capabilities.testFlag(Capability::Inference))
            updateQuota(usage.service, usage.quotas);
    });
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
                    dictionaryModel(data.entries), data.retryable, data.preview);
    });
}

QVariantList Controller::usage() const
{
    return Usage::history();
}

QVariantMap Controller::glossary() const
{
    const auto &data = terms.snapshot();
    const auto &book = data.active;
    QVariantList books;
    for (const auto &item : data.books)
        books.append(QVariantMap{{"id", item.id}, {"name", item.name}});
    QVariantMap current;
    if (book.id) {
        current = {{"id", book.id}, {"name", book.name}, {"description", book.description},
                   {"threshold", book.threshold}, {"model", book.models.value(settings.translator)}};
    }
    QVariantList entries;
    for (const auto &entry : data.entries) {
        entries.append(QVariantMap{{"id", entry.id}, {"source", entry.source}, {"translation", entry.translation},
                                   {"automatic", entry.automatic}, {"contextCount", entry.contextCount}});
    }
    return {{"books", books}, {"active", book.id}, {"book", current}, {"entries", entries},
            {"language", data.language}, {"discovery", terms.canDiscover()}, {"resolution", terms.canResolve()},
            {"resolving", terms.resolving()}, {"failed", terms.failed()}, {"error", terms.error()}};
}

void Controller::configureGlossary()
{
    terms.configure(settings);
}

QVariantMap Controller::preferences() const
{
    QVariantList pairs;
    if (models) {
        QHash<QString, QString> labels;
        for (const auto &item : languages.options("targets")) {
            const auto target = item.toMap();
            labels.insert(target.value("id").toString(), target.value("label").toString());
        }
        const auto name = [&](const QString &code) {
            return labels.value(code == "en" ? QString("EN-US") : code.toUpper(), code);
        };
        for (const auto &pair : models->pairs())
            pairs.append(QVariantMap{{"id", pair.id()}, {"bytes", pair.bytes},
                                     {"label", name(pair.source) + " → " + name(pair.target)}});
    }
    QVariantMap baseUrls;
    for (auto it = settings.baseUrls.cbegin(); it != settings.baseUrls.cend(); ++it)
        baseUrls.insert(it.key(), it.value());
    QVariantList efforts{QVariantMap{{"id", "default"}, {"label", qtTrId("effort.default")}}};
    for (const auto &level : Settings::effortLevels)
        efforts.append(QVariantMap{{"id", level}, {"label", qtTrId(qPrintable("effort." + level))}});
    const auto *translator = catalog.find(View::Translation, settings.translator);
    const auto *dictionary = catalog.find(View::Dictionary, settings.dictionary);
    const bool offline = catalog.offline(settings);
    QVariantList translators, dictionaries, credentials, endpoints, quotaServices;
    QSet<QString> seen;
    for (const auto &service : catalog.services) {
        const auto &env = service.keyEnv;
        const bool ready = service.chatgpt ? service.chatgpt->state()["ready"].toBool()
                                           : env.isEmpty() || !settings.apiKeys.value(env).isEmpty();
        const auto label = languages.translate(nullptr, qPrintable("service." + service.id));
        const QVariantMap option{{"id", service.id}, {"label", label.isEmpty() ? service.label : label},
                                 {"ready", ready}, {"key", env}, {"keyLabel", service.keyLabel},
                                 {"offline", service.capabilities.testFlag(Capability::Offline)},
                                 {"chatgpt", bool(service.chatgpt)},
                                 {"inference", service.capabilities.testFlag(Capability::Inference)},
                                 {"supportsEffort", service.capabilities.testFlag(Capability::ReasoningEffort)},
                                 {"reasoningEffort", settings.reasoningEfforts.value(service.id, "default")},
                                 {"defaultBaseUrl", service.defaultBaseUrl},
                                 {"canRefresh", bool(service.fetchQuota)}};
        if (service.supports(View::Translation))
            translators.append(option);
        if (service.supports(View::Dictionary))
            dictionaries.append(option);
        if (!service.defaultBaseUrl.isEmpty())
            endpoints.append(option);
        if (&service == translator || (&service == dictionary && !offline && service.id != settings.translator
                                        && service.capabilities.testFlag(Capability::Inference)))
            quotaServices.append(option);
        if (!env.isEmpty() && !seen.contains(env)) {
            const bool managed = storedKeys.contains(env) || settings.apiKeys.value(env) != environment.value(env);
            const bool stored = ready && storedKeys.value(env).toString() == settings.apiKeys.value(env);
            credentials.append(QVariantMap{{"id", env}, {"label", service.keyLabel}, {"ready", ready},
                                           {"managed", managed}, {"stored", stored}});
            seen.insert(env);
        }
    }
    return {{"translators", translators}, {"dictionaries", dictionaries}, {"credentials", credentials},
            {"storeAvailable", bool(vault)}, {"baseUrls", baseUrls},
            {"endpoints", endpoints}, {"quotaServices", quotaServices},
            {"translationChatGpt", translator && translator->chatgpt},
            {"dictionaryChatGpt", dictionary && dictionary->chatgpt},
            {"effortLevels", efforts},
            {"uiLanguages", languages.options("ui")}, {"uiLanguage", languages.uiLanguage()},
            {"targets", languages.options("targets")}, {"ocrOptions", languages.options("ocr")},
            {"translationId", settings.translator}, {"dictionaryId", settings.dictionary},
            {"offlineModels", pairs}, {"offlineModel", settings.offlineModel},
            {"closeOnClickOutside", settings.closeOnClickOutside},
            {"offline", offline}, {"configDir", QDir::toNativeSeparators(AppSettings::directory())},
            {"language", settings.language}, {"model", settings.model}, {"ocr", settings.ocrLanguages}};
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

QVariantMap Controller::offline() const
{
    QStringList installed;
    if (!models)
        return {};
    for (const auto &pair : models->pairs())
        if (models->installed(pair.id()))
            installed.append(pair.id());
    return {{"installed", installed}, {"active", models->active()},
            {"progress", models->progress()}, {"error", models->error()}};
}

void Controller::removeModel(const QString &id)
{
    if (!models)
        return;
    if (catalog.offline(settings) && settings.offlineModel == id)
        session.dismiss();
    models->remove(id);
}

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

void Controller::updateQuota(const QString &id, const QuotaResult &result)
{
    Log::write(result ? Log::Debug : Log::Warning, "quota.updated",
               {{"service", id}, {"success", bool(result)}});
    QVariantList rows;
    const auto append = [&](const char *label, Quota amount) {
        if (amount.used >= 0)
            rows.append(QVariantMap{{"label", label}, {"used", amount.used}, {"limit", amount.limit}});
    };
    if (result) {
        append("quota.requests", result->requests);
        append("quota.tokens", result->tokens);
        append("quota.characters", result->characters);
        append("quota.keyCharacters", result->keyCharacters);
    }
    limits.insert(id, QVariantMap{{"rows", rows}, {"error", result ? QString() : result.error()},
                                  {"time", QDateTime::currentDateTime().toString("MM/dd HH:mm")}});
    emit quotasChanged();
}

void Controller::refreshQuota()
{
    const auto id = settings.translator;
    if (busy || limits.value(id).toMap().value("loading").toBool()) {
        Log::write(Log::Debug, "quota.refresh_skipped", {{"reason", busy ? "keyring_busy" : "already_loading"}});
        return;
    }
    const auto *service = catalog.find(View::Translation, id);
    if (!service || !service->fetchQuota)
        return;
    const auto url = settings.baseUrls.value(id);
    const auto base = parseBaseUrl(url.isEmpty() ? service->defaultBaseUrl : url);
    if (!base.isValid())
        return updateQuota(id, tl::make_unexpected(qtTrId("error.baseUrl")));
    Log::write(Log::Debug, "quota.refresh_started", {{"service", id}});
    limits.insert(id, QVariantMap{{"loading", true}});
    emit quotasChanged();
    quotaContext = std::make_unique<QObject>();
    service->fetchQuota(base, settings.apiKeys.value(service->keyEnv), quotaContext.get(),
                        [this, id](QuotaResult result) { updateQuota(id, result); });
}

void Controller::begin(bool ocr)
{
    if (busy) {
        Log::write(Log::Debug, "capture.keyring_busy");
        return;
    }
    if (!ocr && capture.awaitingSelection()) {
        Log::write(Log::Debug, "capture.cancel_requested", {{"reason", "repeated_activation"}});
        return session.dismiss();
    }
    session.begin(ocr ? CaptureMode::Ocr : CaptureMode::Text, settings);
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

void Controller::copy(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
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
    if (opening && settings.closeOnClickOutside)
        window->requestActivate();
    return wayland ? pos : QPoint{};
}
