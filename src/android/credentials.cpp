#include "desktop/credentialstore.h"
#include <QCoreApplication>
#include <QJniObject>

namespace {
class AndroidStore final : public CredentialStore
{
public:
    std::optional<QByteArray> read() const override
    {
        const QJniObject context = QNativeInterface::QAndroidApplication::context();
        const auto data = context.callObjectMethod("readKeys", "()Ljava/lang/String;");
        if (!data.isValid())
            return std::nullopt;
        return data.toString().toUtf8();
    }

    bool write(const QByteArray &data) const override
    {
        return QNativeInterface::QAndroidApplication::context().callMethod<jboolean>(
            "writeKeys", QString::fromUtf8(data));
    }
};
}

std::shared_ptr<CredentialStore> CredentialStore::system()
{
    return std::make_shared<AndroidStore>();
}
