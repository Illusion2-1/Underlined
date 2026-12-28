#pragma once

#include <QJsonObject>
#include <QLockFile>

namespace ChatGpt {
// Lock before reading the latest token set and keep the lock through rotation.
class Profiles
{
public:
    explicit Profiles(const QString &directory);
    bool begin();
    bool save() const;
    void end();
    QJsonObject data;
    QJsonObject account(const QString &id) const;
    void put(const QString &id, const QJsonObject &account);

private:
    const QString path;
    QLockFile lock;
};
}
