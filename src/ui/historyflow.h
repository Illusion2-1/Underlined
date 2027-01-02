#pragma once

#include <QObject>
#include <QVariantMap>
#include <memory>
#include <utility>

struct ApiCatalog;
class HistoryReader;
class Session;
class SqliteHistory;
class UserSettings;

class HistoryFlow final : public QObject
{
    Q_OBJECT
public:
    HistoryFlow(Session &session, UserSettings &config, const ApiCatalog &catalog);
    std::shared_ptr<HistoryReader> reader() const;
    QVariantMap settings() const;
    QVariantMap lastCall() const { return report; }
    QVariantList entries() const;
    QVariantMap latest() const;
    void preview(const QString &query);
    bool configure(int limit, const QString &eviction, bool allowModel);
    bool read(qint64 id);
    bool update(qint64 id, const QString &source, const QString &translation, int rating);
    bool remove(qint64 id);
    bool clear();

signals:
    void changed();
    void callChanged();
    void previewReady(QVariantMap result);

private:
    std::pair<QString, QString> languages() const;
    void record(const QString &source, const QString &translation);
    void invalidateSearch();
    bool afterChange(bool saved);

    UserSettings &config;
    const ApiCatalog &catalog;
    const std::shared_ptr<SqliteHistory> store;
    QVariantMap report;
    quint64 previewGeneration = 0;
};
