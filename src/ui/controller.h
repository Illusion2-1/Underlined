#pragma once

#include "glossaryflow.h"
#include "historyflow.h"
#include "resultmodel.h"
#include "settingsflow.h"
#include "usagetracker.h"
#include "core/application/session.h"
#include "core/application/glossaryservice.h"
#include <QUrl>
#include <QtQml/qqmlregistration.h>

class Controller final : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by main")
    Q_PROPERTY(QVariantMap glossary READ glossary NOTIFY glossaryChanged)
    Q_PROPERTY(QVariantMap glossaryStatus READ glossaryStatus NOTIFY glossaryStatusChanged)
    Q_PROPERTY(QVariantMap preferences READ preferences NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap historySettings READ historySettings NOTIFY historyChanged)
    Q_PROPERTY(QVariantMap latestTranslation READ latestTranslation NOTIFY historyChanged)
    Q_PROPERTY(QVariantMap lastHistoryCall READ lastHistoryCall NOTIFY historyCallChanged)
    Q_PROPERTY(QStringList logLevels READ logLevels CONSTANT)
    Q_PROPERTY(QString logLevel READ logLevel NOTIFY logLevelChanged)
    Q_PROPERTY(QString logLevelOverride READ logLevelOverride CONSTANT)
    Q_PROPERTY(QString preprocessingScript READ preprocessingScript NOTIFY preprocessingScriptChanged)
    Q_PROPERTY(QVariantMap modelCatalogs READ modelCatalogs NOTIFY modelCatalogsChanged)
    Q_PROPERTY(QVariantMap chatgpt READ chatgpt NOTIFY chatGptChanged)
    Q_PROPERTY(QVariantMap offline READ offline NOTIFY offlineChanged)
    Q_PROPERTY(QVariantList usage READ usage NOTIFY usageChanged)
    Q_PROPERTY(QVariantMap quotas READ quotas NOTIFY quotasChanged)
    Q_PROPERTY(bool keyringBusy READ keyringBusy NOTIFY keyringBusyChanged)
    Q_PROPERTY(ResultModel result READ result NOTIFY resultChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    Controller(Session &session, GlossaryService &terms,
               const ApiCatalog &catalog,
               std::shared_ptr<CredentialStore> vault = {});
    QVariantList usage() const;
    QVariantMap quotas() const { return tracker.quotas(); }
    bool keyringBusy() const { return credentials.busy(); }
    Q_INVOKABLE void refreshQuota();
    QVariantMap preferences() const;
    QVariantMap historySettings() const { return history.settings(); }
    QVariantMap latestTranslation() const { return history.latest(); }
    QVariantMap lastHistoryCall() const { return history.lastCall(); }
    Q_INVOKABLE void previewHistory(const QString &query) { history.preview(query); }
    Q_INVOKABLE QVariantList historyEntries() const { return history.entries(); }
    Q_INVOKABLE bool setHistory(int limit, const QString &eviction, bool allowModel)
    { return !keyringBusy() && history.configure(limit, eviction, allowModel); }
    Q_INVOKABLE bool readHistory(qint64 id) { return history.read(id); }
    Q_INVOKABLE bool updateHistory(qint64 id, const QString &source, const QString &translation, int rating)
    { return history.update(id, source, translation, rating); }
    Q_INVOKABLE bool removeHistory(qint64 id) { return history.remove(id); }
    Q_INVOKABLE bool clearHistory() { return history.clear(); }
    void startSetup();
    Q_INVOKABLE bool skipSetup();
    Q_INVOKABLE void importLink(const QString &link);
    QVariantMap glossary() const;
    QVariantMap glossaryStatus() const;
    Q_INVOKABLE QVariantMap previewGlossary(const QUrl &file) { return books.preview(file); }
    Q_INVOKABLE void discardGlossaryImport() { books.discard(); }
    Q_INVOKABLE QUrl glossaryExportUrl() const { return books.exportUrl(); }
    Q_INVOKABLE QString exportGlossary(const QUrl &file) const { return books.exportTo(file); }
    Q_INVOKABLE bool saveGlossary(int id, const QString &name, const QString &description,
                                  int threshold, const QString &model, const QString &effort = {},
                                  const QString &rules = {}, bool importing = false, int contextSource = 0)
    { return books.save(id, name, description, threshold, model, effort, rules, importing, contextSource); }
    Q_INVOKABLE bool activateGlossary(int id) { return terms.activate(id); }
    Q_INVOKABLE bool removeGlossary(int id) { return terms.removeBook(id); }
    Q_INVOKABLE QStringList termContexts(int id) const { return terms.contexts(id); }
    Q_INVOKABLE bool saveTerm(int id, const QString &source, const QString &translation,
                              const QVariantMap &usage = {});
    Q_INVOKABLE bool removeTerm(int id) { return terms.removeTerm(id); }
    Q_INVOKABLE void retryGlossary() { terms.retry(); }
    QStringList logLevels() const;
    QString logLevel() const { return config.logLevel(); }
    QString logLevelOverride() const;
    Q_INVOKABLE bool setLogLevel(const QString &level);
    QString preprocessingScript() const { return config.current().preprocessingScript; }
    Q_INVOKABLE QString setPreprocessingScript(const QString &script);
    Q_INVOKABLE QVariantMap previewPreprocessing(const QString &script, const QString &sample) const;
    QVariantMap offline() const;
    QVariantMap modelCatalogs() const;
    Q_INVOKABLE void refreshModels(const QString &id, const QString &url, const QString &key);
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
    const ResultModel &result() const { return currentResult; }
    QString status() const { return message; }
    int count() const { return completed; }
    Q_INVOKABLE void apply(const QVariantMap &values);
    Q_INVOKABLE void prepareOnline();
    const UserSettings &settings() const { return config; }
    void begin(CaptureMode mode);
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
    void historyChanged();
    void historyCallChanged();
    void historyPreviewReady(QVariantMap result);
    void logLevelChanged();
    void preprocessingScriptChanged();
    void offlineChanged();
    void modelCatalogsChanged();
    void chatGptChanged();
    void chatGptWelcome();
    void saveFinished(QString error);
    void keyringBusyChanged();
    void usageChanged();
    void quotasChanged();
    void statusChanged();
    void countChanged();
    void hidden();
    void resultChanged();
private:
    void loadModels();
    Session &session;
    GlossaryService &terms;
    const ApiCatalog catalog;
    Credentials credentials;
    UserSettings config;
    HistoryFlow history;
    GlossaryFlow books;
    UsageTracker tracker;
    std::shared_ptr<OfflineModels> models;
    std::shared_ptr<ChatGptAccount> account;
    SettingsFlow settingsFlow;
    QString message;
    int completed = 0;
    ResultModel currentResult;
};
