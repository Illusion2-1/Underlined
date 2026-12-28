#include "profiles.h"
#include "core/log.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>
#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>

namespace {
QByteArray protect(QByteArray bytes, bool encrypt)
{
    DATA_BLOB in{DWORD(bytes.size()), reinterpret_cast<BYTE *>(bytes.data())}, out{};
    const auto ok = encrypt
        ? CryptProtectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
        : CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
    if (!ok)
        return {};
    QByteArray result(reinterpret_cast<char *>(out.pbData), out.cbData);
    LocalFree(out.pbData);
    return result;
}
}
#endif

namespace ChatGpt {
namespace {
bool profileFailure(const char *reason)
{
    Log::write(Log::Warning, "chatgpt.profile_unavailable", {{"reason", reason}});
    return false;
}
}

Profiles::Profiles(const QString &directory)
    : path(directory + "/chatgpt.json"), lock(path + ".lock")
{
    lock.setStaleLockTime(0);
}

bool Profiles::begin()
{
    const QFileInfo info(path);
    if (!info.dir().mkpath("."))
        return profileFailure("directory_unavailable");
    if (!lock.tryLock())
        return profileFailure("lock_failed");
    if (!info.exists() && !info.isSymLink()) {
        data = {{"host", "urn:uuid:" + QUuid::createUuid().toString(QUuid::WithoutBraces)},
                {"accounts", QJsonObject{}}};
        return true;
    }
    QFile file(path);
    if (!info.isFile() || info.isSymLink() || !file.open(QIODevice::ReadOnly))
        return profileFailure("read_failed");
#ifdef Q_OS_UNIX
    if (file.permissions() & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther))
        return profileFailure("unsafe_permissions");
#endif
    auto bytes = file.readAll();
#ifdef Q_OS_WIN
    bytes = protect(bytes, false);
#endif
    auto saved = QJsonDocument::fromJson(bytes).object();
    if (!saved["accounts"].isObject() || !saved["host"].toString().startsWith("urn:uuid:"))
        return profileFailure("invalid_data");
    data = saved;
    return true;
}

void Profiles::end()
{
    if (lock.isLocked())
        lock.unlock();
}

bool Profiles::save() const
{
    QSaveFile file(path);
    if (!lock.isLocked() || !file.open(QIODevice::WriteOnly))
        return profileFailure("open_for_write_failed");
    auto bytes = QJsonDocument(data).toJson(QJsonDocument::Compact);
#ifdef Q_OS_WIN
    bytes = protect(bytes, true);
#else
    if (!file.setPermissions(QFile::ReadOwner | QFile::WriteOwner))
        return profileFailure("set_permissions_failed");
#endif
    if (bytes.isEmpty() || file.write(bytes) != bytes.size() || !file.commit())
        return profileFailure("write_failed");
    return true;
}

QJsonObject Profiles::account(const QString &id) const
{
    return data["accounts"].toObject().value(id).toObject();
}

void Profiles::put(const QString &id, const QJsonObject &account)
{
    auto accounts = data["accounts"].toObject();
    accounts.insert(id, account);
    data["accounts"] = accounts;
}
}
