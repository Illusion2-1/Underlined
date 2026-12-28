#pragma once

#include "requestfactory.h"
#include <QMap>
#include <QSet>
#include <QTimer>
#include <functional>
class Glossary final : public QObject
{
    Q_OBJECT
public:
    explicit Glossary(const RequestFactory &factory);
    ~Glossary() override;
    void configure(const Settings &settings, bool inference);
    QVariantMap state() const;
    QStringList contexts(int termId) const;
    bool saveBook(int id, const QString &name, const QString &description, int threshold,
                  const QString &provider, const QString &model);
    bool activate(int id);
    bool removeBook(int id);
    bool saveTerm(int id, const QString &source, const QString &translation);
    bool removeTerm(int id);
    void retry();

    Terminology lookup(const QString &source) const;
    void record(const QString &source, const QList<TermObservation> &observations);

signals:
    void changed();
    void edited();
    void measured(RequestUsage usage);

private:
    bool open();
    bool reload();
    bool change(const std::function<bool()> &action, bool manual);
    bool reject(const char *message);
    bool execute(const QString &sql, const QVariantList &values = {}) const;
    void cancel();
    void schedule();
    void resolveNext();

    const RequestFactory &factory;
    const QString connection;
    Settings settings;
    bool inference = false;
    QString language;
    QVariantList books;
    QVariantMap book;
    QVariantList entries;
    QMap<QString, QString> terms;
    int active = 0;
    int resolving = 0;
    QTimer queue;
    std::unique_ptr<Requester> job;
    QSet<int> failed;
    QString error;
    QString resolutionError;
};
