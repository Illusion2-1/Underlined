#pragma once

#include <QObject>
#include <QUrl>
#include <QVariantMap>
#include <functional>

// Only display data and actions cross into the UI. Credentials stay in the adapter.
class ChatGptAccount : public QObject
{
    Q_OBJECT
public:
    using Browser = std::function<bool(const QUrl &)>;
    virtual QVariantMap state() const = 0;
    virtual void prepare() = 0;
    virtual void signIn(int account, bool consent, Browser open) = 0;
    virtual void cancel() = 0;
    virtual void signOut() = 0;
    virtual void loadModels() = 0;
    virtual void chooseModel(const QString &slug) = 0;

signals:
    void changed();
    void accountChanged();
    void welcome();
};
