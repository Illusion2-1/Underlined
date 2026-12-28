#include "desktop/credentialstore.h"
#include <Security/Security.h>

namespace {
CFMutableDictionaryRef itemQuery()
{
    auto query = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                           &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(query, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(query, kSecAttrService, CFSTR("io.underlined.Underlined"));
    CFDictionarySetValue(query, kSecAttrAccount, CFSTR("api-keys"));
    return query;
}

class MacCredentials final : public CredentialStore
{
public:
    std::optional<QByteArray> read() const override
    {
        auto query = itemQuery();
        CFDictionarySetValue(query, kSecReturnData, kCFBooleanTrue);
        CFTypeRef result = nullptr;
        const auto status = SecItemCopyMatching(query, &result);
        CFRelease(query);
        if (status == errSecItemNotFound)
            return QByteArray{};
        if (status != errSecSuccess)
            return std::nullopt;
        const auto data = static_cast<CFDataRef>(result);
        const QByteArray bytes(reinterpret_cast<const char *>(CFDataGetBytePtr(data)), CFDataGetLength(data));
        CFRelease(data);
        return bytes;
    }

    bool write(const QByteArray &data) const override
    {
        auto query = itemQuery();
        if (data.isEmpty()) {
            const auto status = SecItemDelete(query);
            CFRelease(query);
            return status == errSecSuccess || status == errSecItemNotFound;
        }
        const auto bytes = CFDataCreate(nullptr, reinterpret_cast<const UInt8 *>(data.constData()), data.size());
        auto update = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                                 &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(update, kSecValueData, bytes);
        auto status = SecItemUpdate(query, update);
        if (status == errSecItemNotFound) {
            CFDictionarySetValue(query, kSecValueData, bytes);
            status = SecItemAdd(query, nullptr);
        }
        CFRelease(update);
        CFRelease(bytes);
        CFRelease(query);
        return status == errSecSuccess;
    }
};
}

std::shared_ptr<CredentialStore> CredentialStore::system()
{
    return std::make_shared<MacCredentials>();
}
