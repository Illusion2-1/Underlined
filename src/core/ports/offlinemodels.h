#pragma once

#include <QObject>

struct LanguagePair {
    QString source;
    QString target;
    qint64 bytes;
    QString id() const { return source + "_" + target; }
};

class OfflineModels : public QObject
{
    Q_OBJECT
public:
    virtual QList<LanguagePair> pairs() const = 0;
    virtual bool installed(const QString &id) const = 0;
    virtual void download(const QString &id) = 0;
    virtual void cancel() = 0;
    virtual void remove(const QString &id) = 0;
    virtual void unload() = 0;

    QString active() const { return downloading; }
    int progress() const { return percent; }
    QString error() const { return failure; }

signals:
    void changed();

protected:
    QString downloading;
    int percent = 0;
    QString failure;
};
