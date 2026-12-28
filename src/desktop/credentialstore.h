#pragma once

#include <QByteArray>
#include <memory>
#include <optional>

// One application item so a save that changes multiple API keys is a single write.
// Empty data means no item. A failed read must never be treated as an empty store.
class CredentialStore
{
public:
    virtual ~CredentialStore() = default;
    virtual std::optional<QByteArray> read() const = 0;
    virtual bool write(const QByteArray &data) const = 0;

    static std::shared_ptr<CredentialStore> system();
};
