#include "desktop/credentialstore.h"
#include <windows.h>
#include <wincred.h>

namespace {
constexpr wchar_t target[] = L"io.underlined.Underlined/api-keys";

class WindowsCredentials final : public CredentialStore
{
public:
    std::optional<QByteArray> read() const override
    {
        PCREDENTIALW item = nullptr;
        if (!CredReadW(target, CRED_TYPE_GENERIC, 0, &item)) {
            if (GetLastError() == ERROR_NOT_FOUND)
                return QByteArray{};
            return std::nullopt;
        }
        const QByteArray data(reinterpret_cast<const char *>(item->CredentialBlob), item->CredentialBlobSize);
        CredFree(item);
        return data;
    }

    bool write(const QByteArray &data) const override
    {
        if (data.isEmpty())
            return CredDeleteW(target, CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND;
        if (data.size() > CRED_MAX_CREDENTIAL_BLOB_SIZE)
            return false;
        CREDENTIALW item{};
        item.Type = CRED_TYPE_GENERIC;
        item.TargetName = const_cast<LPWSTR>(target);
        item.UserName = const_cast<LPWSTR>(L"Underlined");
        item.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char *>(data.constData()));
        item.CredentialBlobSize = static_cast<DWORD>(data.size());
        item.Persist = CRED_PERSIST_LOCAL_MACHINE;
        return CredWriteW(&item, 0);
    }
};
}

std::shared_ptr<CredentialStore> CredentialStore::system()
{
    return std::make_shared<WindowsCredentials>();
}
