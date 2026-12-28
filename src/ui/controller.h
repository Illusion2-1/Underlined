#pragma once

#include "languages.h"
#include "desktop/credentialstore.h"
#include "desktop/screencapture.h"
#include "desktop/desktop.h"
#include "core/apicatalog.h"
#include "core/session.h"
#include <QJsonObject>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

class Controller final : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by main")
    Q_PROPERTY(QVariantMap glossary READ glossary NOTIFY glossaryChanged)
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
    Q_PROPERTY(QStringList shortcuts READ shortcuts NOTIFY shortcutsChanged)
    Q_PROPERTY(QString shortcutEditor READ shortcutEditor CONSTANT)
    Q_PROPERTY(bool hasOcr READ hasOcr CONSTANT)
public:
    Controller(Session &session, ScreenCapture &capture, Shortcuts &shortcuts, const ApiCatalog &catalog,
               std::shared_ptr<CredentialStore> vault = {});
    QVariantList usage() const { return Usage::history(); }
    QVariantMap quotas() const { return limits; }
    bool keyringBusy() const { return busy; }
    Q_INVOKABLE void refreshQuota();
    QVariantMap preferences() const;
    QVariantMap glossary() const { return session.glossary.state(); }
    Q_INVOKABLE bool saveGlossary(int id, const QString &name, const QString &description,
                                  int threshold, const QString &model)
    { return session.glossary.saveBook(id, name, description, threshold, settings.translator, model); }
    Q_INVOKABLE bool activateGlossary(int id) { return session.glossary.activate(id); }
    Q_INVOKABLE bool removeGlossary(int id) { return session.glossary.removeBook(id); }
    Q_INVOKABLE QStringList termContexts(int id) const { return session.glossary.contexts(id); }
    Q_INVOKABLE bool saveTerm(int id, const QString &source, const QString &translation)
    { return session.glossary.saveTerm(id, source, translation); }
    Q_INVOKABLE bool removeTerm(int id) { return session.glossary.removeTerm(id); }
    Q_INVOKABLE void retryGlossary() { session.glossary.retry(); }
    QStringList logLevels() const;
    QString logLevel() const { return preferredLogLevel; }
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
    QStringList shortcuts() const;
    bool hasOcr() const;
    QString shortcutEditor() const { return hotkeys.editor(); }
    Q_INVOKABLE void configureShortcuts();
    Q_INVOKABLE void showHint(QWindow *window);

    Q_INVOKABLE void apply(const QVariantMap &values);
    Q_INVOKABLE void prepareOnline();
    Q_INVOKABLE void begin(bool ocr);
    Q_INVOKABLE void showOverlay(QWindow *window);
    Q_INVOKABLE void select(QPoint from, QPoint to) { capture.select(from, to); }
    Q_INVOKABLE void toggle() { session.toggle(); }
    Q_INVOKABLE void retry() { session.retry(); }
    Q_INVOKABLE void dismiss() { session.dismiss(); }
    Q_INVOKABLE void copy(const QString &text);
    Q_INVOKABLE QPoint place(QWindow *window, QSize size, bool moved, QPoint delta);
signals:
    void glossaryChanged();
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
                bool preview);
private:
    void configureGlossary();
    bool usesApiKey(const Settings &values) const;
    QJsonObject settingsLogFields() const;
    void loadKeys(const QVariantMap &pending = {});
    void commit(const Settings &next, const QString &uiLanguage);
    void updateQuota(const QString &id, const QuotaResult &result);

    std::shared_ptr<CredentialStore> vault;
    QJsonObject storedKeys;
    QHash<QString, QString> environment;
    bool keysLoaded = false;
    bool busy = false;
    QVariantMap limits;
    std::unique_ptr<QObject> quotaContext;
    Session &session;
    ScreenCapture &capture;
    Shortcuts &hotkeys;
    const ApiCatalog catalog;
    std::shared_ptr<OfflineModels> models;
    std::shared_ptr<ChatGptAccount> account;
    Settings settings;
    QString preferredLogLevel;
    Languages languages;
    QString message;
    int completed = 0;
    QStringList labels{"", "", "shortcuts.registering"};
    QPoint anchor;
};
