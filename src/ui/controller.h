#pragma once

#include "credentials.h"
#include "settings.h"
#include "usagetracker.h"
#ifndef Q_OS_ANDROID
#include "desktop/screencapture.h"
#include "desktop/desktop.h"
#endif
#include "core/application/session.h"
#include "core/application/glossaryservice.h"
#include <QUrl>
#include <QWindow>
#include <QtQml/qqmlregistration.h>
#include <optional>

class Controller final : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by main")
    Q_PROPERTY(QVariantMap glossary READ glossary NOTIFY glossaryChanged)
    Q_PROPERTY(QVariantMap glossaryStatus READ glossaryStatus NOTIFY glossaryStatusChanged)
    Q_PROPERTY(QVariantMap preferences READ preferences NOTIFY settingsChanged)
    Q_PROPERTY(QStringList logLevels READ logLevels CONSTANT)
    Q_PROPERTY(QString logLevel READ logLevel NOTIFY logLevelChanged)
    Q_PROPERTY(QString logLevelOverride READ logLevelOverride CONSTANT)
    Q_PROPERTY(QVariantMap chatgpt READ chatgpt NOTIFY chatGptChanged)
    Q_PROPERTY(QVariantMap offline READ offline NOTIFY offlineChanged)
    Q_PROPERTY(QVariantList usage READ usage NOTIFY usageChanged)
    Q_PROPERTY(QVariantMap quotas READ quotas NOTIFY quotasChanged)
    Q_PROPERTY(bool keyringBusy READ keyringBusy NOTIFY keyringBusyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
#ifndef Q_OS_ANDROID
    Q_PROPERTY(QStringList shortcuts READ shortcuts NOTIFY shortcutsChanged)
    Q_PROPERTY(QString shortcutEditor READ shortcutEditor CONSTANT)
    Q_PROPERTY(bool hasOcr READ hasOcr CONSTANT)
#endif
public:
    Controller(Session &session, GlossaryService &terms,
#ifndef Q_OS_ANDROID
               ScreenCapture &capture, Shortcuts &shortcuts,
#endif
               const ApiCatalog &catalog,
               std::shared_ptr<CredentialStore> vault = {});
    QVariantList usage() const;
    QVariantMap quotas() const { return tracker.quotas(); }
    bool keyringBusy() const { return credentials.busy(); }
    Q_INVOKABLE void refreshQuota();
    QVariantMap preferences() const;
    void startSetup();
    Q_INVOKABLE bool skipSetup();
    Q_INVOKABLE void importLink(const QString &link);
    QVariantMap glossary() const;
    QVariantMap glossaryStatus() const;
    Q_INVOKABLE QVariantMap previewGlossary(const QUrl &file);
    Q_INVOKABLE void discardGlossaryImport() { pendingImport.reset(); }
    Q_INVOKABLE QUrl glossaryExportUrl() const;
    Q_INVOKABLE QString exportGlossary(const QUrl &file) const;
    Q_INVOKABLE bool saveGlossary(int id, const QString &name, const QString &description,
                                  int threshold, const QString &model, const QString &effort = {},
                                  bool importing = false);
    Q_INVOKABLE bool activateGlossary(int id) { return terms.activate(id); }
    Q_INVOKABLE bool removeGlossary(int id) { return terms.removeBook(id); }
    Q_INVOKABLE QStringList termContexts(int id) const { return terms.contexts(id); }
    Q_INVOKABLE bool saveTerm(int id, const QString &source, const QString &translation)
    { return terms.saveTerm(id, source, translation); }
    Q_INVOKABLE bool removeTerm(int id) { return terms.removeTerm(id); }
    Q_INVOKABLE void retryGlossary() { terms.retry(); }
    QStringList logLevels() const;
    QString logLevel() const { return config.logLevel(); }
    QString logLevelOverride() const;
    Q_INVOKABLE bool setLogLevel(const QString &level);
    QVariantMap offline() const;
    QVariantMap chatgpt() const { return account ? account->state() : QVariantMap{}; }
    Q_INVOKABLE void prepareChatGpt() { if (account) account->prepare(); }
    Q_INVOKABLE void signInChatGpt(int index, bool consent);
    Q_INVOKABLE void cancelChatGpt() { if (account) account->cancel(); }
    Q_INVOKABLE void signOutChatGpt() { if (account) account->signOut(); }
    Q_INVOKABLE void reloadChatGptModels() { if (account) account->loadModels(); }
    Q_INVOKABLE void chooseChatGptModel(const QString &id) { if (account) account->chooseModel(id); }
    Q_INVOKABLE void manageChatGptUsage();
    Q_INVOKABLE void downloadModel(const QString &id) { if (models) models->download(id); }
    Q_INVOKABLE void cancelDownload() { if (models) models->cancel(); }
    Q_INVOKABLE void removeModel(const QString &id);
    QString status() const { return message; }
    int count() const { return completed; }
    Q_INVOKABLE void apply(const QVariantMap &values);
    Q_INVOKABLE void prepareOnline();
#ifdef Q_OS_ANDROID
    void begin(CaptureMode mode) { session.begin(mode, config.current); }
#else
    QStringList shortcuts() const;
    bool hasOcr() const;
    QString shortcutEditor() const { return hotkeys.editor(); }
    Q_INVOKABLE void configureShortcuts();
    Q_INVOKABLE void showHint(QWindow *window);

    Q_INVOKABLE void begin(bool ocr);
    Q_INVOKABLE void showOverlay(QWindow *window);
    Q_INVOKABLE void select(QPoint from, QPoint to) { capture.select(from, to); }
    Q_INVOKABLE QPoint place(QWindow *window, QSize size, bool moved, QPoint delta);
#endif
    Q_INVOKABLE void toggle() { session.toggle(); }
    Q_INVOKABLE void retry() { session.retry(); }
    Q_INVOKABLE void dismiss() { session.dismiss(); }
    Q_INVOKABLE void copy(const QString &text);
signals:
    void setupRequested(QVariantList modes);
    void importRequested(QVariantMap options);
    void glossaryChanged();
    void glossaryStatusChanged();
    void settingsChanged();
    void logLevelChanged();
    void offlineChanged();
    void chatGptChanged();
    void chatGptWelcome();
    void saveFinished(QString error);
    void keyringBusyChanged();
    void usageChanged();
    void quotasChanged();
    void statusChanged();
    void countChanged();
    void shortcutsChanged();
    void shortcutConfigurationFailed();
    void nativeHint();
    void selectionEnded();
    void selecting(bool ocr);
    void hidden();
    void result(QString content, bool dictionary, bool error, bool switchable, QVariantList entries, bool retryable,
                bool preview, QStringList progress = {}, bool streamed = false);
private:
    void loadKeys(const QVariantMap &pending = {});
    void commit(const Settings &next, const QString &uiLanguage);

    Session &session;
    GlossaryService &terms;
    std::optional<QList<SharedTerm>> pendingImport;
#ifndef Q_OS_ANDROID
    ScreenCapture &capture;
    Shortcuts &hotkeys;
#endif
    const ApiCatalog catalog;
    Credentials credentials;
    UserSettings config;
    UsageTracker tracker;
    std::shared_ptr<OfflineModels> models;
    std::shared_ptr<ChatGptAccount> account;
    QString message;
    int completed = 0;
    QStringList labels{"", "", "shortcuts.registering"};
    QPoint anchor;
};
